#include "JsonTelemetryWriter.h"
#include "ModestLog.h"
#include <cmath>

namespace {
static constexpr char LOG_TAG[] = "TelemetryWriter";
static constexpr size_t JSON_TELEMETRY_BUFFER_TERMINATOR_RESERVE = 1;
static constexpr unsigned char JSON_CONTROL_CHARACTER_LIMIT = 0x20;
static constexpr int HEX_DIGIT_SHIFT = 4;
static constexpr unsigned char HEX_DIGIT_MASK = 0x0F;
static constexpr int JSON_FLOAT_DECIMAL_PRECISION = 2;
static constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
}

JsonTelemetryWriter::JsonTelemetryWriter() {
    buffer[0] = '{';
    position = 1;
}

void JsonTelemetryWriter::writeCommaIfNeeded() {
    if (!firstField && !overflow && position < JSON_TELEMETRY_BUFFER_SIZE - JSON_TELEMETRY_BUFFER_TERMINATOR_RESERVE) {
        buffer[position++] = ',';
    }
    firstField = false;
}

bool JsonTelemetryWriter::appendCharacter(const char character) {
    if (position >= JSON_TELEMETRY_BUFFER_SIZE - JSON_TELEMETRY_BUFFER_TERMINATOR_RESERVE) {
        overflow = true;
        buffer[JSON_TELEMETRY_BUFFER_SIZE - JSON_TELEMETRY_BUFFER_TERMINATOR_RESERVE] = '\0';
        return false;
    }

    buffer[position++] = character;
    buffer[position] = '\0';
    return true;
}

bool JsonTelemetryWriter::writeEscapedString(const char* value) {
    if (value == nullptr || overflow || !appendCharacter('"')) return false;

    const auto* current = reinterpret_cast<const unsigned char*>(value);
    while (*current != '\0') {
        const char* escapedCharacter = nullptr;
        switch (*current) {
            case '"': escapedCharacter = "\\\""; break;
            case '\\': escapedCharacter = "\\\\"; break;
            case '\b': escapedCharacter = "\\b"; break;
            case '\f': escapedCharacter = "\\f"; break;
            case '\n': escapedCharacter = "\\n"; break;
            case '\r': escapedCharacter = "\\r"; break;
            case '\t': escapedCharacter = "\\t"; break;
            default: break;
        }

        if (escapedCharacter != nullptr) {
            for (const char* character = escapedCharacter; *character != '\0'; ++character) {
                if (!appendCharacter(*character)) return false;
            }
        } else if (*current < JSON_CONTROL_CHARACTER_LIMIT) {
            if (!appendCharacter('\\') || !appendCharacter('u') || !appendCharacter('0') ||
                !appendCharacter('0') || !appendCharacter(HEX_DIGITS[*current >> HEX_DIGIT_SHIFT]) ||
                !appendCharacter(HEX_DIGITS[*current & HEX_DIGIT_MASK])) {
                return false;
            }
        } else if (!appendCharacter(static_cast<char>(*current))) {
            return false;
        }

        ++current;
    }

    return appendCharacter('"');
}

bool JsonTelemetryWriter::writeFieldName(const char* name) {
    if (overflow || finalized) return false;
    if (name == nullptr) {
        overflow = true;
        buffer[position] = '\0';
        MODEST_LOG_E(LOG_TAG, "Null JSON field name");
        return false;
    }

    writeCommaIfNeeded();

    if (!writeEscapedString(name) || !appendCharacter(':')) {
        overflow = true;
        MODEST_LOG_E(LOG_TAG, "Buffer overflow writing field name: %s", name);
        buffer[position] = '\0';
        return false;
    }
    return true;
}

void JsonTelemetryWriter::field(const char* name, const int32_t value) {
    if (!writeFieldName(name)) return;
    if (overflow) return;

    const int written = snprintf(buffer + position, JSON_TELEMETRY_BUFFER_SIZE - position, "%d", value);
    if (written < 0 || static_cast<size_t>(written) >= JSON_TELEMETRY_BUFFER_SIZE - position) {
        overflow = true;
        MODEST_LOG_E(LOG_TAG, "Buffer overflow writing int field: %s", name);
        buffer[position] = '\0';
        return;
    }
    position += written;
}

void JsonTelemetryWriter::field(const char* name, const float value) {
    if (overflow || finalized) return;
    if (!std::isfinite(value)) {
        overflow = true;
        buffer[position] = '\0';
        MODEST_LOG_E(LOG_TAG, "Non-finite float value for JSON field: %s", name != nullptr ? name : "(null)");
        return;
    }
    if (!writeFieldName(name)) return;

    const int written = snprintf(buffer + position, JSON_TELEMETRY_BUFFER_SIZE - position, "%.*f", JSON_FLOAT_DECIMAL_PRECISION, value);
    if (written < 0 || static_cast<size_t>(written) >= JSON_TELEMETRY_BUFFER_SIZE - position) {
        overflow = true;
        MODEST_LOG_E(LOG_TAG, "Buffer overflow writing float field: %s", name);
        buffer[position] = '\0';
        return;
    }
    position += written;
}

void JsonTelemetryWriter::field(const char* name, const bool value) {
    if (!writeFieldName(name)) return;
    if (overflow) return;

    const char* boolStr = value ? "true" : "false";
    const int written = snprintf(buffer + position, JSON_TELEMETRY_BUFFER_SIZE - position, "%s", boolStr);
    if (written < 0 || static_cast<size_t>(written) >= JSON_TELEMETRY_BUFFER_SIZE - position) {
        overflow = true;
        MODEST_LOG_E(LOG_TAG, "Buffer overflow writing bool field: %s", name);
        buffer[position] = '\0';
        return;
    }
    position += written;
}

void JsonTelemetryWriter::field(const char* name, const char* value) {
    if (!writeFieldName(name)) return;
    if (overflow) return;

    if (value == nullptr) {
        const int written = snprintf(buffer + position, JSON_TELEMETRY_BUFFER_SIZE - position, "null");
        if (written < 0 || static_cast<size_t>(written) >= JSON_TELEMETRY_BUFFER_SIZE - position) {
            overflow = true;
            MODEST_LOG_E(LOG_TAG, "Buffer overflow writing null string: %s", name);
            buffer[position] = '\0';
            return;
        }
        position += written;
        return;
    }

    if (!writeEscapedString(value)) {
        overflow = true;
        MODEST_LOG_E(LOG_TAG, "Buffer overflow writing string field: %s", name);
        buffer[position] = '\0';
        return;
    }
}

void JsonTelemetryWriter::finalize() {
    if (finalized) return;
    finalized = true;
    if (overflow) return;

    if (position < JSON_TELEMETRY_BUFFER_SIZE - JSON_TELEMETRY_BUFFER_TERMINATOR_RESERVE) {
        buffer[position++] = '}';
        buffer[position] = '\0';
    } else {
        overflow = true;
        MODEST_LOG_E(LOG_TAG, "Buffer overflow on finalize");
        buffer[JSON_TELEMETRY_BUFFER_SIZE - JSON_TELEMETRY_BUFFER_TERMINATOR_RESERVE] = '\0';
    }
}

const char* JsonTelemetryWriter::getString() const {
    if (overflow) {
        return "";
    }
    return buffer;
}

bool JsonTelemetryWriter::hasOverflow() const {
    return overflow;
}
