#!/usr/bin/env python3
"""Run or verify the isolated ClimateDataUploader Wokwi API fixture."""

import argparse
import json
import math
import secrets
import ssl
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.error import URLError
from urllib.request import urlopen


EXPECTED_CLIMATE_SAMPLES = {
    (27.0, 65.0),
    (18.0, 42.0),
}
MAXIMUM_REQUEST_BODY_BYTES = 8192


class ApiState:
    def __init__(self):
        self.token_requests = 0
        self.telemetry_attempts = 0
        self.retryable_failures = 0
        self.accepted_uploads = 0
        self.invalid_payloads = 0
        self.unauthorized_requests = 0
        self.samples_seen = set()
        self.lock = threading.Lock()

    def as_json(self):
        with self.lock:
            return {
                "tokenRequests": self.token_requests,
                "telemetryAttempts": self.telemetry_attempts,
                "retryableFailures": self.retryable_failures,
                "acceptedUploads": self.accepted_uploads,
                "invalidPayloads": self.invalid_payloads,
                "unauthorizedRequests": self.unauthorized_requests,
                "uniqueExpectedSamplesSeen": len(self.samples_seen),
            }

    def increment(self, counter_name):
        with self.lock:
            setattr(self, counter_name, getattr(self, counter_name) + 1)

    def record_telemetry(self, sample):
        with self.lock:
            self.telemetry_attempts += 1
            self.samples_seen.add(sample)
            if self.telemetry_attempts == 1:
                self.retryable_failures += 1
                return True
            self.accepted_uploads += 1
            return False


class ClimateDataUploaderApiHandler(BaseHTTPRequestHandler):
    server_version = "ClimateDataUploaderTestAPI/1.0"

    def log_message(self, format_string, *args):
        print(f"[test API] {self.command} {self.path} {format_string % args}", flush=True)

    def send_json(self, status_code, payload):
        response_body = json.dumps(payload).encode("utf-8")
        self.send_response(status_code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(response_body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(response_body)

    def do_GET(self):
        if self.path == "/health":
            self.send_json(200, {"ready": True})
            return

        if self.path == "/auth/token":
            self.server.api_state.increment("token_requests")
            self.send_json(200, {"token": self.server.test_token})
            return

        if self.path == "/__test/status":
            self.send_json(200, self.server.api_state.as_json())
            return

        self.send_json(404, {"error": "not found"})

    def do_POST(self):
        if self.path != "/telemetry":
            self.send_json(404, {"error": "not found"})
            return

        if self.headers.get("Authorization") != f"Bearer {self.server.test_token}":
            self.server.api_state.increment("unauthorized_requests")
            self.send_json(401, {"error": "unauthorized"})
            return

        try:
            content_length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            self.server.api_state.increment("invalid_payloads")
            self.send_json(400, {"error": "invalid content length"})
            return

        if content_length <= 0 or content_length > MAXIMUM_REQUEST_BODY_BYTES:
            self.server.api_state.increment("invalid_payloads")
            self.send_json(400, {"error": "invalid request size"})
            return

        try:
            payload = json.loads(self.rfile.read(content_length))
            temperature = payload["temperatureInCelsius"]
            humidity = payload["humidityInPercentage"]
        except (json.JSONDecodeError, KeyError, TypeError, UnicodeDecodeError):
            self.server.api_state.increment("invalid_payloads")
            self.send_json(400, {"error": "invalid telemetry payload"})
            return

        if (isinstance(temperature, bool) or not isinstance(temperature, (int, float)) or
                isinstance(humidity, bool) or not isinstance(humidity, (int, float)) or
                not math.isfinite(temperature) or not math.isfinite(humidity)):
            self.server.api_state.increment("invalid_payloads")
            self.send_json(400, {"error": "invalid climate values"})
            return

        sample = (float(temperature), float(humidity))
        if sample not in EXPECTED_CLIMATE_SAMPLES:
            self.server.api_state.increment("invalid_payloads")
            self.send_json(400, {"error": "unexpected simulated sample"})
            return

        if self.server.api_state.record_telemetry(sample):
            self.send_json(503, {"error": "one-time simulated service interruption"})
            return

        self.send_json(201, {"status": "accepted"})


def create_server(host, port):
    server = ThreadingHTTPServer((host, port), ClimateDataUploaderApiHandler)
    server.daemon_threads = True
    server.api_state = ApiState()
    server.test_token = secrets.token_urlsafe(24)
    return server


def verify_fixture(base_url, ca_certificate=None):
    try:
        tls_context = ssl.create_default_context(cafile=ca_certificate) if ca_certificate else None
        with urlopen(f"{base_url.rstrip('/')}/__test/status", timeout=5, context=tls_context) as response:
            status = json.loads(response.read())
    except (OSError, URLError, json.JSONDecodeError) as error:
        print(f"Could not read test API status: {error}", file=sys.stderr)
        return 1

    required_counts = {
        "tokenRequests": 1,
        "telemetryAttempts": 2,
        "retryableFailures": 1,
        "acceptedUploads": 1,
        "uniqueExpectedSamplesSeen": len(EXPECTED_CLIMATE_SAMPLES),
    }
    failures = [
        f"{name}={status.get(name, 0)} (expected at least {minimum})"
        for name, minimum in required_counts.items()
        if status.get(name, 0) < minimum
    ]
    if status.get("invalidPayloads", 0) != 0:
        failures.append(f"invalidPayloads={status['invalidPayloads']} (expected 0)")
    if status.get("unauthorizedRequests", 0) != 0:
        failures.append(f"unauthorizedRequests={status['unauthorizedRequests']} (expected 0)")
    if failures:
        print("Test API validation failed: " + "; ".join(failures), file=sys.stderr)
        return 1

    print("Test API validation passed: token, DHT22 payloads, one retryable failure, and accepted replay.")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1", help="local fixture bind address")
    parser.add_argument("--port", type=int, default=8080, help="fixture port")
    parser.add_argument("--verify", action="store_true", help="verify an already-running fixture")
    parser.add_argument("--url", default="http://127.0.0.1:8080", help="fixture base URL for --verify")
    parser.add_argument("--ca-certificate", help="CA PEM file when --verify uses HTTPS")
    parser.add_argument("--tls-certfile", help="optional TLS certificate for a Private Gateway setup")
    parser.add_argument("--tls-keyfile", help="TLS private key matching --tls-certfile")
    arguments = parser.parse_args()

    if arguments.verify:
        return verify_fixture(arguments.url, arguments.ca_certificate)
    if bool(arguments.tls_certfile) != bool(arguments.tls_keyfile):
        parser.error("--tls-certfile and --tls-keyfile must be supplied together")

    server = create_server(arguments.host, arguments.port)
    if arguments.tls_certfile:
        tls_context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls_context.load_cert_chain(arguments.tls_certfile, arguments.tls_keyfile)
        server.socket = tls_context.wrap_socket(server.socket, server_side=True)

    scheme = "https" if arguments.tls_certfile else "http"
    print(f"Test API fixture ready at {scheme}://{arguments.host}:{arguments.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())