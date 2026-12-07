#!/usr/bin/env python3
"""Run MqttTlsDevice against an isolated TLS broker and verify published telemetry."""

import json
import math
import queue
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path


DEFAULT_SIMULATION_TIMEOUT_MILLISECONDS = 120000
SUBSCRIBER_READY_TIMEOUT_SECONDS = 20
SUBSCRIBER_MESSAGE_TIMEOUT_SECONDS = 15
MQTT_TEST_TOPIC_PREFIX = "modest-iot/test/mqtt-tls/"
EXPECTED_TELEMETRY_FIELDS = {
    "temperatureCelsius",
    "humidityPercentage",
    "pressureHectopascals",
}


def read_string_setting(source, setting_name):
    match = re.search(
        rf"\b{re.escape(setting_name)}\s*\[\]\s*=\s*\"((?:\\.|[^\"\\])*)\"\s*;",
        source,
    )
    if match is None:
        raise ValueError(f"Missing {setting_name} in local secrets.h")
    try:
        return json.loads(f'"{match.group(1)}"')
    except json.JSONDecodeError as error:
        raise ValueError(f"Invalid string value for {setting_name} in local secrets.h") from error


def load_test_configuration(secrets_path):
    try:
        source = secrets_path.read_text(encoding="utf-8")
    except OSError as error:
        raise ValueError("Create local secrets.h from secrets.h.example first") from error

    broker_host = read_string_setting(source, "MQTT_BROKER_HOST")
    publish_topic = read_string_setting(source, "MQTT_PUBLISH_TOPIC")
    client_identifier = read_string_setting(source, "MQTT_CLIENT_IDENTIFIER")
    wireless_ssid = read_string_setting(source, "WIFI_SSID")
    ca_match = re.search(
        r"\bMQTT_BROKER_CA_CERTIFICATE\s*\[\]\s*=\s*R\"PEM\((.*?)\)PEM\"\s*;",
        source,
        re.DOTALL,
    )
    port_match = re.search(r"\bMQTT_BROKER_PORT\s*=\s*(\d+)\s*;", source)

    if ca_match is None:
        raise ValueError("MQTT_BROKER_CA_CERTIFICATE must contain a PEM block in local secrets.h")
    ca_certificate = ca_match.group(1).strip() + "\n"
    if ("-----BEGIN CERTIFICATE-----" not in ca_certificate or
            "-----END CERTIFICATE-----" not in ca_certificate or
            "Replace this text" in ca_certificate):
        raise ValueError("Replace the CA placeholder with the isolated test broker's trusted CA")
    if port_match is None:
        raise ValueError("Missing MQTT_BROKER_PORT in local secrets.h")

    broker_port = int(port_match.group(1))
    if not broker_host or any(character.isspace() for character in broker_host):
        raise ValueError("Set MQTT_BROKER_HOST to the isolated TLS test broker hostname")
    if not 1 <= broker_port <= 65535:
        raise ValueError("MQTT_BROKER_PORT must be between 1 and 65535")
    if not wireless_ssid:
        raise ValueError("Set WIFI_SSID; Wokwi uses Wokwi-GUEST with an empty password")
    if not publish_topic.startswith(MQTT_TEST_TOPIC_PREFIX):
        raise ValueError(f"Use a test-only topic under {MQTT_TEST_TOPIC_PREFIX}")

    run_identifier = publish_topic[len(MQTT_TEST_TOPIC_PREFIX):]
    if not re.fullmatch(r"[A-Za-z0-9_-]{8,64}", run_identifier):
        raise ValueError("The final topic segment must be a unique 8-64 character run ID")
    if run_identifier not in client_identifier:
        raise ValueError("MQTT_CLIENT_IDENTIFIER must include the same unique run ID as the topic")

    return broker_host, broker_port, publish_topic, ca_certificate


def start_subscriber(subscriber_path, broker_host, broker_port, publish_topic, ca_path):
    subscriber = subprocess.Popen(
        [
            subscriber_path,
            "-h", broker_host,
            "-p", str(broker_port),
            "--cafile", str(ca_path),
            "--tls-version", "tlsv1.2",
            "-V", "mqttv311",
            "-t", publish_topic,
            "-q", "1",
            "-W", "180",
            "-d",
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
    )
    received_messages = queue.Queue()
    subscription_acknowledged = threading.Event()
    subscriber_errors = []

    def collect_messages():
        for line in subscriber.stdout:
            received_messages.put(line.rstrip("\r\n"))
        received_messages.put(None)

    def collect_debug_output():
        for line in subscriber.stderr:
            subscriber_errors.append(line.rstrip("\r\n"))
            if "suback" in line.lower():
                subscription_acknowledged.set()

    output_threads = (
        threading.Thread(target=collect_messages, daemon=True),
        threading.Thread(target=collect_debug_output, daemon=True),
    )
    for output_thread in output_threads:
        output_thread.start()
    return subscriber, received_messages, subscription_acknowledged, subscriber_errors, output_threads


def stop_subscriber(subscriber, output_threads):
    if subscriber.poll() is None:
        subscriber.send_signal(signal.SIGINT)
        try:
            subscriber.wait(timeout=5)
        except subprocess.TimeoutExpired:
            subscriber.terminate()
            try:
                subscriber.wait(timeout=5)
            except subprocess.TimeoutExpired:
                subscriber.kill()
                subscriber.wait()
    for output_thread in output_threads:
        output_thread.join(timeout=2)


def wait_for_subscription(subscriber, subscription_acknowledged, subscriber_errors):
    deadline = time.monotonic() + SUBSCRIBER_READY_TIMEOUT_SECONDS
    while time.monotonic() < deadline:
        if subscription_acknowledged.is_set():
            return True
        if subscriber.poll() is not None:
            break
        time.sleep(0.1)

    print("TLS subscriber did not receive a subscription acknowledgment.", file=sys.stderr)
    for line in subscriber_errors[-12:]:
        print(line, file=sys.stderr)
    return False


def run_scenario(wokwi_cli_path, example_directory):
    command = [
        wokwi_cli_path,
        ".",
        "--scenario",
        "scenario.yaml",
        "--timeout",
        str(DEFAULT_SIMULATION_TIMEOUT_MILLISECONDS),
    ]
    try:
        result = subprocess.run(
            command,
            cwd=example_directory,
            check=False,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            timeout=DEFAULT_SIMULATION_TIMEOUT_MILLISECONDS / 1000 + 60,
        )
    except subprocess.TimeoutExpired:
        print("Wokwi CLI exceeded its bounded scenario timeout.", file=sys.stderr)
        return 1

    print(result.stdout, end="", flush=True)
    return result.returncode


def read_telemetry_messages(received_messages):
    deadline = time.monotonic() + SUBSCRIBER_MESSAGE_TIMEOUT_SECONDS
    payloads = []
    while time.monotonic() < deadline:
        try:
            message = received_messages.get(timeout=max(0.1, deadline - time.monotonic()))
        except queue.Empty:
            break
        if message is None:
            break
        payloads.append(message)
    return payloads


def validate_telemetry(payloads):
    if len(payloads) < 2:
        raise ValueError(f"Expected two telemetry messages, received {len(payloads)}")

    samples = []
    for index, payload_text in enumerate(payloads, start=1):
        try:
            payload = json.loads(payload_text)
        except json.JSONDecodeError as error:
            raise ValueError(f"Telemetry message {index} is not valid JSON") from error
        if not isinstance(payload, dict) or not EXPECTED_TELEMETRY_FIELDS.issubset(payload):
            raise ValueError(f"Telemetry message {index} is missing expected BME280 fields")

        sample = {}
        for field in EXPECTED_TELEMETRY_FIELDS:
            value = payload[field]
            if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
                raise ValueError(f"Telemetry message {index} has an invalid {field} value")
            sample[field] = float(value)
        samples.append(sample)

    temperature_values = [sample["temperatureCelsius"] for sample in samples]
    humidity_values = [sample["humidityPercentage"] for sample in samples]
    pressure_values = [sample["pressureHectopascals"] for sample in samples]
    if any(not 20.0 <= value <= 30.0 for value in temperature_values):
        raise ValueError("BME280 reference temperature is outside the expected simulator range")
    if any(not 20.0 <= value <= 80.0 for value in humidity_values):
        raise ValueError("BME280 reference humidity is outside the expected simulator range")
    if max(temperature_values) - min(temperature_values) > 0.05:
        raise ValueError("The BME280 temperature should remain fixed across pressure controls")
    if max(humidity_values) - min(humidity_values) > 0.05:
        raise ValueError("The BME280 humidity should remain fixed across pressure controls")
    if max(pressure_values) - min(pressure_values) < 1.0:
        raise ValueError("The controlled BME280 pressure did not change between telemetry messages")


def main():
    example_directory = Path(__file__).resolve().parent
    try:
        broker_host, broker_port, publish_topic, ca_certificate = load_test_configuration(
            example_directory / "secrets.h"
        )
    except ValueError as error:
        print(f"Configuration error: {error}", file=sys.stderr)
        return 2

    subscriber_path = shutil.which("mosquitto_sub")
    wokwi_cli_path = shutil.which("wokwi-cli")
    if subscriber_path is None or wokwi_cli_path is None:
        print("Install mosquitto_sub and wokwi-cli, then retry.", file=sys.stderr)
        return 2

    build_directory = example_directory / "build" / "wokwi"
    build_directory.mkdir(parents=True, exist_ok=True)
    subscriber = None
    output_threads = ()
    ca_path = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="ascii",
            dir=build_directory,
            prefix="mqtt-tls-test-ca-",
            suffix=".pem",
            delete=False,
        ) as ca_file:
            ca_file.write(ca_certificate)
            ca_path = Path(ca_file.name)

        (subscriber, received_messages, subscription_acknowledged,
         subscriber_errors, output_threads) = start_subscriber(
             subscriber_path,
             broker_host,
             broker_port,
             publish_topic,
             ca_path,
         )
        if not wait_for_subscription(subscriber, subscription_acknowledged, subscriber_errors):
            return 1

        print("TLS subscriber is ready on the isolated run-scoped topic; starting Wokwi.", flush=True)
        scenario_result = run_scenario(wokwi_cli_path, example_directory)
        if scenario_result != 0:
            return scenario_result

        stop_subscriber(subscriber, output_threads)
        try:
            telemetry_payloads = read_telemetry_messages(received_messages)
            validate_telemetry(telemetry_payloads)
        except ValueError as error:
            print(f"Subscriber validation failed: {error}", file=sys.stderr)
            return 1

        print("TLS MQTT validation passed: BME280 fields were received and controlled pressure changed.")
        return 0
    finally:
        if subscriber is not None:
            stop_subscriber(subscriber, output_threads)
        if ca_path is not None:
            ca_path.unlink(missing_ok=True)


if __name__ == "__main__":
    sys.exit(main())