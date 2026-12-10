import json
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen

from test_api import create_server, verify_fixture


class ClimateDataUploaderApiFixtureTests(unittest.TestCase):
    def setUp(self):
        self.server = create_server("127.0.0.1", 0)
        self.server.test_token = "fixture-test-token"
        self.server_thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.server_thread.start()
        host, port = self.server.server_address
        self.base_url = f"http://{host}:{port}"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.server_thread.join(timeout=2)

    def post_sample(self, temperature=27, humidity=65, authorization="Bearer fixture-test-token"):
        request = Request(
            f"{self.base_url}/telemetry",
            data=json.dumps({
                "temperatureInCelsius": temperature,
                "humidityInPercentage": humidity,
            }).encode("utf-8"),
            headers={"Authorization": authorization, "Content-Type": "application/json"},
            method="POST",
        )
        try:
            with urlopen(request, timeout=2) as response:
                return response.status
        except HTTPError as error:
            status_code = error.code
            error.close()
            return status_code

    def test_authentication_and_retryable_failure_then_success(self):
        with urlopen(f"{self.base_url}/auth/token", timeout=2) as response:
            token_body = response.read().decode("utf-8")
        self.assertIn('"token": "', token_body)
        token_response = json.loads(token_body)
        self.assertEqual("fixture-test-token", token_response["token"])

        self.assertEqual(503, self.post_sample())
        self.assertEqual(201, self.post_sample())
        self.assertEqual(201, self.post_sample(temperature=18, humidity=42))
        state = self.server.api_state.as_json()
        self.assertEqual(1, state["tokenRequests"])
        self.assertEqual(3, state["telemetryAttempts"])
        self.assertEqual(1, state["retryableFailures"])
        self.assertEqual(2, state["acceptedUploads"])
        self.assertEqual(0, state["invalidPayloads"])
        self.assertEqual(0, verify_fixture(self.base_url))

    def test_fixture_rejects_bad_auth_and_unexpected_sensor_values(self):
        self.assertEqual(401, self.post_sample(authorization="Bearer wrong"))
        self.assertEqual(400, self.post_sample(temperature=99, humidity=65))
        state = self.server.api_state.as_json()
        self.assertEqual(1, state["unauthorizedRequests"])
        self.assertEqual(1, state["invalidPayloads"])
        self.assertEqual(0, state["telemetryAttempts"])


if __name__ == "__main__":
    unittest.main()