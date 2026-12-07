#!/usr/bin/env python3
"""Run the RemoteLedController Wokwi scenario and publish commands after MQTT readiness."""

import argparse
import json
import queue
import re
import subprocess
import sys
import threading
import time
import uuid
from pathlib import Path


READINESS_MARKER = "MQTT_COMMAND_SUBSCRIPTION_READY topic="
EXPECTED_TOPIC_PREFIX = "modest-iot/remote-led-controller/"
COMMANDS = (
    {"commandId": 400},
    {"commandId": 304, "payload": 128},
    {"commandId": 401},
    {"commandId": 300},
    {"commandId": 301},
)


def stream_output(process, output_lines):
    for line in process.stdout:
        sys.stdout.write(line)
        sys.stdout.flush()
        output_lines.put(line)
    output_lines.put(None)


def publish_commands(arguments, topic):
    publisher_client_identifier = f"remote-led-publisher-{uuid.uuid4().hex}"
    for command in COMMANDS:
        subprocess.run(
            [
                arguments.mosquitto_pub,
                "-h",
                arguments.broker,
                "-p",
                str(arguments.port),
                "-i",
                publisher_client_identifier,
                "-t",
                topic,
                "-q",
                "1",
                "-m",
                json.dumps(command, separators=(",", ":")),
            ],
            check=True,
            timeout=arguments.publisher_timeout,
        )


def stop_process(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--broker", required=True, help="Test broker hostname as seen by this publisher")
    parser.add_argument("--port", type=int, default=1883, help="Plaintext test broker port (default: 1883)")
    parser.add_argument("--scenario", default="scenario.yaml", help="Wokwi scenario file")
    parser.add_argument("--wokwi-cli", default="wokwi-cli", help="Wokwi CLI executable")
    parser.add_argument("--mosquitto-pub", default="mosquitto_pub", help="Mosquitto publisher executable")
    parser.add_argument("--readiness-timeout", type=float, default=90,
                        help="Seconds to wait for the broker subscription readiness marker")
    parser.add_argument("--wall-timeout", type=float, default=240,
                        help="Maximum wall-clock seconds for the complete scenario")
    parser.add_argument("--publisher-timeout", type=float, default=10,
                        help="Seconds allowed for each command publication")
    parser.add_argument("--simulation-timeout", type=int, default=120000,
                        help="Wokwi simulation timeout in milliseconds")
    arguments = parser.parse_args()

    if not 1 <= arguments.port <= 65535:
        parser.error("--port must be between 1 and 65535")

    example_directory = Path(__file__).resolve().parent
    process = subprocess.Popen(
        [
            arguments.wokwi_cli,
            ".",
            "--scenario",
            arguments.scenario,
            "--timeout",
            str(arguments.simulation_timeout),
        ],
        cwd=example_directory,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    output_lines = queue.Queue()
    output_thread = threading.Thread(target=stream_output, args=(process, output_lines), daemon=True)
    output_thread.start()

    try:
        readiness_deadline = time.monotonic() + arguments.readiness_timeout
        topic = None
        while topic is None:
            remaining_time = readiness_deadline - time.monotonic()
            if remaining_time <= 0:
                raise TimeoutError("Timed out waiting for the MQTT command subscription readiness marker")

            try:
                line = output_lines.get(timeout=remaining_time)
            except queue.Empty as error:
                raise TimeoutError("Timed out waiting for the MQTT command subscription readiness marker") from error

            if line is None:
                raise RuntimeError(f"Wokwi exited before subscription readiness (exit code {process.wait()})")

            match = re.search(re.escape(READINESS_MARKER) + r"([^\s]+)", line)
            if match:
                topic = match.group(1)

        if not topic.startswith(EXPECTED_TOPIC_PREFIX) or not topic.endswith("/commands"):
            raise RuntimeError("The readiness marker contained an unexpected command topic")

        publish_commands(arguments, topic)

        scenario_deadline = time.monotonic() + arguments.wall_timeout
        while True:
            remaining_time = scenario_deadline - time.monotonic()
            if remaining_time <= 0:
                raise TimeoutError("Timed out waiting for the Wokwi scenario to complete")

            try:
                line = output_lines.get(timeout=remaining_time)
            except queue.Empty as error:
                raise TimeoutError("Timed out waiting for the Wokwi scenario to complete") from error

            if line is None:
                exit_code = process.wait()
                if exit_code != 0:
                    raise RuntimeError(f"Wokwi scenario failed with exit code {exit_code}")
                return 0
    except (OSError, RuntimeError, subprocess.SubprocessError, TimeoutError) as error:
        print(f"RemoteLedController integration test failed: {error}", file=sys.stderr)
        stop_process(process)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
