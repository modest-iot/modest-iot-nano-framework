#!/usr/bin/env python3
"""Run the Wokwi scenario and publish test commands after subscription readiness."""

import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path


COMMANDS = (
    (400, 0),
    (304, 128),
    (401, 0),
    (300, 0),
    (301, 0),
)
MQTT_TOPIC_PREFIX = "modest-iot/remote-led-controller/"


def read_string_setting(source, setting_name):
    match = re.search(
        rf"\b{re.escape(setting_name)}\s*\[\]\s*=\s*\"([^\"]*)\"",
        source,
    )
    if match is None:
        raise ValueError(f"Missing {setting_name} in local secrets.h")
    return match.group(1)


def load_test_configuration(secrets_path):
    try:
        source = secrets_path.read_text(encoding="utf-8")
    except OSError as error:
        raise ValueError("Create local secrets.h from secrets.h.example first") from error

    broker_address = read_string_setting(source, "MQTT_BROKER_ADDRESS")
    run_identifier = read_string_setting(source, "MQTT_TEST_RUN_IDENTIFIER")
    port_match = re.search(r"\bMQTT_BROKER_PORT\s*=\s*(\d+)\s*;", source)
    if port_match is None:
        raise ValueError("Missing MQTT_BROKER_PORT in local secrets.h")

    if not broker_address:
        raise ValueError("Set MQTT_BROKER_ADDRESS in local secrets.h")
    if not re.fullmatch(r"[A-Za-z0-9_-]+", run_identifier):
        raise ValueError("Set a unique alphanumeric MQTT_TEST_RUN_IDENTIFIER in local secrets.h")

    broker_port = int(port_match.group(1))
    if not 1 <= broker_port <= 65535:
        raise ValueError("MQTT_BROKER_PORT must be between 1 and 65535")

    return broker_address, broker_port, run_identifier


def publish_commands(publisher, host, port, topic):
    for command_identifier, payload_value in COMMANDS:
        payload = json.dumps(
            {"commandId": command_identifier, "payload": payload_value},
            separators=(",", ":"),
        )
        subprocess.run(
            [
                publisher,
                "-h",
                host,
                "-p",
                str(port),
                "-t",
                topic,
                "-q",
                "1",
                "-m",
                payload,
            ],
            check=True,
            stdout=subprocess.DEVNULL,
        )
        print(f"[command publisher] sent commandId={command_identifier} with QoS 1", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--publisher-host",
        help="Broker address used by mosquitto_pub (defaults to MQTT_BROKER_ADDRESS)",
    )
    parser.add_argument(
        "--publisher-port",
        type=int,
        help="Broker port used by mosquitto_pub (defaults to MQTT_BROKER_PORT)",
    )
    arguments = parser.parse_args()

    example_directory = Path(__file__).resolve().parent
    try:
        broker_address, broker_port, run_identifier = load_test_configuration(
            example_directory / "secrets.h"
        )
    except ValueError as error:
        print(f"Configuration error: {error}", file=sys.stderr)
        return 2

    publisher = shutil.which("mosquitto_pub")
    wokwi_cli = shutil.which("wokwi-cli")
    if publisher is None or wokwi_cli is None:
        print("Install wokwi-cli and mosquitto_pub, then retry.", file=sys.stderr)
        return 2

    publisher_host = arguments.publisher_host or broker_address
    publisher_port = broker_port if arguments.publisher_port is None else arguments.publisher_port
    if not 1 <= publisher_port <= 65535:
        print("Publisher port must be between 1 and 65535.", file=sys.stderr)
        return 2

    command_topic = f"{MQTT_TOPIC_PREFIX}{run_identifier}/commands"
    ready_marker = f"MQTT_COMMAND_SUBSCRIPTION_READY topic={command_topic}"
    process = subprocess.Popen(
        [wokwi_cli, ".", "--scenario", "scenario.yaml", "--timeout", "120000"],
        cwd=example_directory,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )

    readiness_observed = False
    publisher_error = None
    try:
        for output_line in process.stdout:
            print(output_line, end="", flush=True)
            if not readiness_observed and ready_marker in output_line:
                readiness_observed = True
                try:
                    publish_commands(publisher, publisher_host, publisher_port, command_topic)
                except (OSError, subprocess.CalledProcessError) as error:
                    publisher_error = error
                    process.terminate()
                    break
    finally:
        process.stdout.close()

    return_code = process.wait()
    if publisher_error is not None:
        print("Command publishing failed after subscription readiness.", file=sys.stderr)
        return 1
    if not readiness_observed:
        print("Scenario ended without the confirmed command-subscription marker; no commands were sent.",
              file=sys.stderr)
        return return_code if return_code != 0 else 1
    return return_code


if __name__ == "__main__":
    sys.exit(main())
