#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "JsonParser.h"

static void assert_true(bool condition, const char* message) {
    if (!condition) {
        std::printf("[FAIL] %s\n", message);
        exit(1);
    }
}

static void assert_false(bool condition, const char* message) {
    if (condition) {
        std::printf("[FAIL] %s\n", message);
        exit(1);
    }
}

static void assert_equal_int(int expected, int actual, const char* message) {
    if (expected != actual) {
        std::printf("[FAIL] %s: expected %d, got %d\n", message, expected, actual);
        exit(1);
    }
}

static void assert_equal_float(float expected, float actual, const char* message) {
    const float diff = (expected > actual) ? (expected - actual) : (actual - expected);
    if (diff > 0.01f) {
        std::printf("[FAIL] %s: expected %.2f, got %.2f\n", message, expected, actual);
        exit(1);
    }
}

int main() {
    // Test 1: parseInt - basic
    {
        const char* json = "{\"commandId\": 42, \"payload\": 100}";
        int value;
        assert_true(JsonParser::parseInt(json, "commandId", &value), "parseInt should find commandId");
        assert_equal_int(42, value, "parseInt should return 42");
    }

    // Test 2: parseInt - second field
    {
        const char* json = "{\"commandId\": 42, \"payload\": 100}";
        int value;
        assert_true(JsonParser::parseInt(json, "payload", &value), "parseInt should find payload");
        assert_equal_int(100, value, "parseInt should return 100");
    }

    // Test 3: parseInt - missing key
    {
        const char* json = "{\"commandId\": 42}";
        int value;
        assert_false(JsonParser::parseInt(json, "missing", &value), "parseInt should fail for missing key");
    }

    // Test 4: parseInt - null inputs
    {
        int value;
        assert_false(JsonParser::parseInt(nullptr, "key", &value), "parseInt should fail with null json");
        assert_false(JsonParser::parseInt("{\"a\":1}", nullptr, &value), "parseInt should fail with null key");
        assert_false(JsonParser::parseInt("{\"a\":1}", "a", nullptr), "parseInt should fail with null outValue");
    }

    // Test 5: parseInt32
    {
        const char* json = "{\"value\": 2147483647}";
        int32_t value;
        assert_true(JsonParser::parseInt32(json, "value", &value), "parseInt32 should find value");
        assert_equal_int(2147483647, static_cast<int>(value), "parseInt32 should return max int32");
    }

    // Test 6: parseInt32 - null outValue
    {
        assert_false(JsonParser::parseInt32("{\"a\":1}", "a", nullptr), "parseInt32 should fail with null outValue");
    }

    // Optional int32 parsing distinguishes missing fields from invalid values
    {
        int32_t value = 17;
        assert_true(JsonParser::parseOptionalInt32("{\"commandId\":1}", "payload", &value) ==
                        JsonParser::OptionalInt32Result::Missing,
                    "parseOptionalInt32 should report a missing field");
        assert_equal_int(17, static_cast<int>(value), "missing optional field should preserve output");

        assert_true(JsonParser::parseOptionalInt32("{\"payload\":-2147483648}", "payload", &value) ==
                        JsonParser::OptionalInt32Result::Valid,
                    "parseOptionalInt32 should accept int32 minimum");
        assert_equal_int(-2147483647 - 1, static_cast<int>(value), "parseOptionalInt32 should return int32 minimum");

        value = 23;
        assert_true(JsonParser::parseOptionalInt32("{\"payload\":2147483648}", "payload", &value) ==
                        JsonParser::OptionalInt32Result::Invalid,
                    "parseOptionalInt32 should reject out-of-range values");
        assert_equal_int(23, static_cast<int>(value), "invalid optional field should preserve output");
    }

    // Test 7: parseFloat
    {
        const char* json = "{\"temperature\": 23.5, \"humidity\": 60.2}";
        float value;
        assert_true(JsonParser::parseFloat(json, "temperature", &value), "parseFloat should find temperature");
        assert_equal_float(23.5f, value, "parseFloat should return 23.5");
    }

    // Test 8: parseFloat - missing key
    {
        const char* json = "{\"temperature\": 23.5}";
        float value;
        assert_false(JsonParser::parseFloat(json, "missing", &value), "parseFloat should fail for missing key");
    }

    // Test 9: parseFloat - null inputs
    {
        float value;
        assert_false(JsonParser::parseFloat(nullptr, "key", &value), "parseFloat should fail with null json");
    }

    // Test 10: parseBool - true
    {
        const char* json = "{\"enabled\": true}";
        bool value;
        assert_true(JsonParser::parseBool(json, "enabled", &value), "parseBool should find enabled");
        assert_true(value, "parseBool should return true");
    }

    // Test 11: parseBool - false
    {
        const char* json = "{\"enabled\": false}";
        bool value;
        assert_true(JsonParser::parseBool(json, "enabled", &value), "parseBool should find enabled");
        assert_false(value, "parseBool should return false");
    }

    // Test 12: parseBool - integer 1
    {
        const char* json = "{\"enabled\": 1}";
        bool value;
        assert_true(JsonParser::parseBool(json, "enabled", &value), "parseBool should parse integer 1");
        assert_true(value, "parseBool should return true for 1");
    }

    // Test 13: parseBool - integer 0
    {
        const char* json = "{\"enabled\": 0}";
        bool value;
        assert_true(JsonParser::parseBool(json, "enabled", &value), "parseBool should parse integer 0");
        assert_false(value, "parseBool should return false for 0");
    }

    // Test 14: parseBool - null inputs
    {
        bool value;
        assert_false(JsonParser::parseBool(nullptr, "key", &value), "parseBool should fail with null json");
    }

    // Test 15: parseString
    {
        const char* json = "{\"name\": \"sensor_01\", \"status\": \"active\"}";
        char buffer[32];
        assert_true(JsonParser::parseString(json, "name", buffer, sizeof(buffer)), "parseString should find name");
        assert_true(strcmp(buffer, "sensor_01") == 0, "parseString should return sensor_01");
    }

    // Test 16: parseString - second field
    {
        const char* json = "{\"name\": \"sensor_01\", \"status\": \"active\"}";
        char buffer[32];
        assert_true(JsonParser::parseString(json, "status", buffer, sizeof(buffer)), "parseString should find status");
        assert_true(strcmp(buffer, "active") == 0, "parseString should return active");
    }

    // Test 17: parseString - missing key
    {
        const char* json = "{\"name\": \"sensor_01\"}";
        char buffer[32];
        assert_false(JsonParser::parseString(json, "missing", buffer, sizeof(buffer)), "parseString should fail for missing key");
    }

    // Test 18: parseString - null inputs
    {
        char buffer[32];
        assert_false(JsonParser::parseString(nullptr, "key", buffer, sizeof(buffer)), "parseString should fail with null json");
        assert_false(JsonParser::parseString("{\"a\":\"b\"}", "a", nullptr, 32), "parseString should fail with null buffer");
        assert_false(JsonParser::parseString("{\"a\":\"b\"}", "a", buffer, 0), "parseString should fail with zero buffer size");
    }

    // Test 19: parseString - buffer overflow protection
    {
        const char* json = "{\"name\": \"very_long_string_that_exceeds_buffer\"}";
        char buffer[8];
        assert_true(JsonParser::parseString(json, "name", buffer, sizeof(buffer)), "parseString should handle small buffer");
        assert_true(buffer[7] == '\0', "parseString should null-terminate within buffer");
    }

    // Test 20: Complex JSON (MQTT command format)
    {
        const char* json = "{\"commandId\": 1, \"commandPayload\": 42}";
        int cmdId;
        int32_t payload;
        assert_true(JsonParser::parseInt(json, "commandId", &cmdId), "parseInt should find commandId");
        assert_equal_int(1, cmdId, "commandId should be 1");
        assert_true(JsonParser::parseInt32(json, "commandPayload", &payload), "parseInt32 should find commandPayload");
        assert_equal_int(42, static_cast<int>(payload), "commandPayload should be 42");
    }

    // Test 21: JSON whitespace around flat-object separators
    {
        const char* json = "{\n\t\"commandId\" \r\n:\t42\n}";
        int value = 0;
        assert_true(JsonParser::parseInt(json, "commandId", &value), "parseInt should accept JSON whitespace around separators");
        assert_equal_int(42, value, "parseInt should return the whitespace-delimited value");
    }

    // Test 22: parseInt rejects non-integer suffixes and values outside int range
    {
        int value = 7;
        assert_false(JsonParser::parseInt("{\"value\":12.5}", "value", &value), "parseInt should reject fractional values");
        assert_false(JsonParser::parseInt("{\"value\":12abc}", "value", &value), "parseInt should reject trailing characters");
        assert_false(JsonParser::parseInt("{\"value\":2147483648}", "value", &value), "parseInt should reject values outside int range");
        assert_equal_int(7, value, "parseInt should not modify output on failure");

        int32_t int32Value = 9;
        assert_false(JsonParser::parseInt32("{\"value\":2147483648}", "value", &int32Value), "parseInt32 should reject values outside int32 range");
        assert_equal_int(9, static_cast<int>(int32Value), "parseInt32 should not modify output on failure");
    }

    // Test 23: parseFloat rejects malformed suffixes and out-of-range values
    {
        float value = 1.0f;
        assert_false(JsonParser::parseFloat("{\"value\":12.5tail}", "value", &value), "parseFloat should reject trailing characters");
        assert_false(JsonParser::parseFloat("{\"value\":1e9999}", "value", &value), "parseFloat should reject overflow");
        assert_equal_float(1.0f, value, "parseFloat should not modify output on failure");
    }

    // Test 24: parseBool accepts only complete literals and documented 1/0 values
    {
        bool value = false;
        assert_false(JsonParser::parseBool("{\"value\":trueX}", "value", &value), "parseBool should reject true prefixes");
        assert_false(JsonParser::parseBool("{\"value\":2}", "value", &value), "parseBool should reject undocumented numeric values");
        assert_false(JsonParser::parseBool("{\"value\":falsehood}", "value", &value), "parseBool should reject false prefixes");
    }

    // Test 25: parseString decodes JSON escapes and UTF-16 surrogate pairs
    {
        const char* json = "{\"text\":\"quote: \\\"\\\\\\n\\t\\/ \\u0041 \\uD83D\\uDE80\"}";
        const char expected[] = "quote: \"\\\n\t/ A " "\xF0\x9F\x9A\x80";
        char buffer[64];
        assert_true(JsonParser::parseString(json, "text", buffer, sizeof(buffer)), "parseString should decode valid JSON escapes");
        assert_true(std::strcmp(buffer, expected) == 0, "parseString should decode quotes, controls, and Unicode");
    }

    // Test 26: parseString rejects malformed escapes and unrepresentable embedded NUL
    {
        char buffer[16];
        assert_false(JsonParser::parseString("{\"text\":\"bad\\q\"}", "text", buffer, sizeof(buffer)), "parseString should reject unknown escapes");
        assert_false(JsonParser::parseString("{\"text\":\"\\uD800x\"}", "text", buffer, sizeof(buffer)), "parseString should reject unpaired high surrogates");
        assert_false(JsonParser::parseString("{\"text\":\"\\uDC00\"}", "text", buffer, sizeof(buffer)), "parseString should reject unpaired low surrogates");
        assert_false(JsonParser::parseString("{\"text\":\"\\u0000\"}", "text", buffer, sizeof(buffer)), "parseString should reject embedded NUL without a length output");
        assert_true(buffer[0] == '\0', "parseString should leave a terminated output on failure");
    }

    // Test 27: parseString truncation preserves complete UTF-8 code points
    {
        const char* json = "{\"text\":\"\\u20ACx\"}";
        char buffer[3];
        assert_true(JsonParser::parseString(json, "text", buffer, sizeof(buffer)), "parseString should safely truncate when output is small");
        assert_true(buffer[0] == '\0', "parseString should not write a partial UTF-8 sequence");
    }

    // Test 28: parseString preserves valid raw UTF-8 and rejects invalid encoding
    {
        const char* json = "{\"text\":\"caf\xC3\xA9\"}";
        const char expected[] = "caf\xC3\xA9";
        char buffer[16];
        assert_true(JsonParser::parseString(json, "text", buffer, sizeof(buffer)), "parseString should accept valid raw UTF-8");
        assert_true(std::strcmp(buffer, expected) == 0, "parseString should preserve raw UTF-8 bytes");

        const char malformedUtf8[] = "{\"text\":\"\xC0\xAF\"}";
        assert_false(JsonParser::parseString(malformedUtf8, "text", buffer, sizeof(buffer)), "parseString should reject overlong UTF-8");
    }

    std::printf("All JsonParser tests passed successfully!\n");
    return 0;
}
