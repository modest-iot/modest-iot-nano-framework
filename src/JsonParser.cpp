/**
 * @file JsonParser.cpp
 * @brief Implements native JSON parser for flat key-value payloads.
 * @ingroup core_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-18
 * @version 1.0
 */

#include "JsonParser.h"
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace {
constexpr char JSON_TRUE_TOKEN[] = "true";
constexpr size_t JSON_TRUE_TOKEN_LENGTH = sizeof(JSON_TRUE_TOKEN) - 1;
constexpr char JSON_FALSE_TOKEN[] = "false";
constexpr size_t JSON_FALSE_TOKEN_LENGTH = sizeof(JSON_FALSE_TOKEN) - 1;

bool isJsonWhitespace(const char character) {
    return character == ' ' || character == '\t' || character == '\n' || character == '\r';
}

const char* skipJsonWhitespace(const char* value) {
    while (isJsonWhitespace(*value)) {
        ++value;
    }
    return value;
}

bool isJsonValueTerminator(const char* valueEnd) {
    const char* nextCharacter = skipJsonWhitespace(valueEnd);
    return *nextCharacter == '\0' || *nextCharacter == ',' || *nextCharacter == '}';
}

bool isDigit(const char character) {
    return character >= '0' && character <= '9';
}

bool parseJsonNumberToken(const char* valueStart, const bool integerOnly, const char** tokenEnd) {
    const char* position = valueStart;
    if (*position == '-') {
        ++position;
    }

    if (*position == '0') {
        ++position;
        if (isDigit(*position)) {
            return false;
        }
    } else if (*position >= '1' && *position <= '9') {
        do {
            ++position;
        } while (isDigit(*position));
    } else {
        return false;
    }

    if (*position == '.') {
        if (integerOnly) {
            return false;
        }
        ++position;
        if (!isDigit(*position)) {
            return false;
        }
        do {
            ++position;
        } while (isDigit(*position));
    }

    if (*position == 'e' || *position == 'E') {
        if (integerOnly) {
            return false;
        }
        ++position;
        if (*position == '+' || *position == '-') {
            ++position;
        }
        if (!isDigit(*position)) {
            return false;
        }
        do {
            ++position;
        } while (isDigit(*position));
    }

    if (!isJsonValueTerminator(position)) {
        return false;
    }
    *tokenEnd = position;
    return true;
}

bool parseSignedIntegerToken(const char* valueStart, long* parsedValue) {
    const char* tokenEnd;
    if (!parseJsonNumberToken(valueStart, true, &tokenEnd)) {
        return false;
    }

    errno = 0;
    char* conversionEnd;
    const long value = strtol(valueStart, &conversionEnd, 10);
    if (errno == ERANGE || conversionEnd != tokenEnd) {
        return false;
    }
    *parsedValue = value;
    return true;
}

bool matchesJsonLiteral(const char* valueStart, const char* token, const size_t tokenLength) {
    return strncmp(valueStart, token, tokenLength) == 0 &&
           isJsonValueTerminator(valueStart + tokenLength);
}

const char* findJsonStringEnd(const char* openingQuote) {
    const char* position = openingQuote + 1;
    while (*position != '\0') {
        if (*position == '\\') {
            if (position[1] == '\0') {
                return nullptr;
            }
            position += 2;
        } else if (*position == '"') {
            return position;
        } else if (static_cast<unsigned char>(*position) < 0x20) {
            return nullptr;
        } else {
            ++position;
        }
    }
    return nullptr;
}

bool parseHexQuad(const char*& position, uint16_t* codeUnit) {
    uint16_t value = 0;
    for (size_t digitIndex = 0; digitIndex < 4; ++digitIndex) {
        const char digit = *position++;
        uint8_t digitValue;
        if (digit >= '0' && digit <= '9') {
            digitValue = static_cast<uint8_t>(digit - '0');
        } else if (digit >= 'a' && digit <= 'f') {
            digitValue = static_cast<uint8_t>(digit - 'a' + 10);
        } else if (digit >= 'A' && digit <= 'F') {
            digitValue = static_cast<uint8_t>(digit - 'A' + 10);
        } else {
            return false;
        }
        value = static_cast<uint16_t>((value << 4) | digitValue);
    }
    *codeUnit = value;
    return true;
}

bool readUtf8CodePoint(const char*& position, uint32_t* codePoint) {
    const unsigned char firstByte = static_cast<unsigned char>(*position++);
    if (firstByte <= 0x7F) {
        *codePoint = firstByte;
        return true;
    }

    uint8_t continuationCount;
    uint32_t value;
    if (firstByte >= 0xC2 && firstByte <= 0xDF) {
        continuationCount = 1;
        value = firstByte & 0x1F;
    } else if (firstByte >= 0xE0 && firstByte <= 0xEF) {
        continuationCount = 2;
        value = firstByte & 0x0F;
    } else if (firstByte >= 0xF0 && firstByte <= 0xF4) {
        continuationCount = 3;
        value = firstByte & 0x07;
    } else {
        return false;
    }

    for (uint8_t continuationIndex = 0; continuationIndex < continuationCount; ++continuationIndex) {
        const unsigned char continuationByte = static_cast<unsigned char>(*position);
        if (continuationByte == '\0' || (continuationByte & 0xC0) != 0x80) {
            return false;
        }
        ++position;
        value = (value << 6) | (continuationByte & 0x3F);
    }

    if ((continuationCount == 2 && value < 0x800) ||
        (continuationCount == 3 && value < 0x10000) ||
        (value >= 0xD800 && value <= 0xDFFF) || value > 0x10FFFF) {
        return false;
    }
    *codePoint = value;
    return true;
}

void appendUtf8CodePoint(const uint32_t codePoint, char* output, const size_t bufferSize,
                         size_t* outputLength, bool* outputTruncated) {
    char encodedBytes[4];
    size_t encodedLength;
    if (codePoint <= 0x7F) {
        encodedBytes[0] = static_cast<char>(codePoint);
        encodedLength = 1;
    } else if (codePoint <= 0x7FF) {
        encodedBytes[0] = static_cast<char>(0xC0 | (codePoint >> 6));
        encodedBytes[1] = static_cast<char>(0x80 | (codePoint & 0x3F));
        encodedLength = 2;
    } else if (codePoint <= 0xFFFF) {
        encodedBytes[0] = static_cast<char>(0xE0 | (codePoint >> 12));
        encodedBytes[1] = static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
        encodedBytes[2] = static_cast<char>(0x80 | (codePoint & 0x3F));
        encodedLength = 3;
    } else {
        encodedBytes[0] = static_cast<char>(0xF0 | (codePoint >> 18));
        encodedBytes[1] = static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F));
        encodedBytes[2] = static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
        encodedBytes[3] = static_cast<char>(0x80 | (codePoint & 0x3F));
        encodedLength = 4;
    }

    const size_t availableLength = bufferSize - 1 - *outputLength;
    if (*outputTruncated || encodedLength > availableLength) {
        *outputTruncated = true;
        return;
    }
    memcpy(output + *outputLength, encodedBytes, encodedLength);
    *outputLength += encodedLength;
}
}

// --- Private Helpers ---

/**
 * @brief Finds the given key in a JSON string and returns a pointer to the
 *        value start position (after the colon and any whitespace).
 * @param jsonString The null-terminated JSON string.
 * @param key The field name to search for.
 * @param[out] keyFound Optional flag set when the matching object-key token is found,
 *                      even if no valid colon or value follows.
 * @return Pointer to the value start position, or nullptr if not found.
 */
static const char* findJsonValueByKey(const char* jsonString, const char* key,
                                      bool* keyFound = nullptr) {
    if (keyFound != nullptr) {
        *keyFound = false;
    }
    if (!jsonString || !key) {
        return nullptr;
    }

    const char* openingQuote = strchr(jsonString, '"');
    while (openingQuote != nullptr) {
        const char* keyStart = openingQuote + 1;
        const char* keyEnd = findJsonStringEnd(openingQuote);
        if (keyEnd == nullptr) return nullptr;

        if (const size_t keyLen = static_cast<size_t>(keyEnd - keyStart);
            strlen(key) == keyLen && strncmp(keyStart, key, keyLen) == 0) {
            const char* precedingToken = openingQuote;
            while (precedingToken > jsonString && isJsonWhitespace(precedingToken[-1])) {
                --precedingToken;
            }
            const bool isObjectKey = precedingToken > jsonString &&
                                     (precedingToken[-1] == '{' || precedingToken[-1] == ',');
            if (keyFound != nullptr && isObjectKey) {
                *keyFound = true;
            }
            // Found the key — accept JSON whitespace around the colon.
            const char* separator = skipJsonWhitespace(keyEnd + 1);
            if (*separator == ':') {
                return skipJsonWhitespace(separator + 1);
            }
        }
        // Look for the next key
        openingQuote = strchr(keyEnd + 1, '"');
    }
    return nullptr;
}

// --- Public API ---

bool JsonParser::parseInt(const char* jsonString, const char* key, int* outValue) {
    if (!outValue) {
        return false;
    }
    const char* valueStart = findJsonValueByKey(jsonString, key);
    if (valueStart == nullptr) {
        return false;
    }
    long parsedValue;
    if (!parseSignedIntegerToken(valueStart, &parsedValue) ||
        parsedValue < std::numeric_limits<int>::min() ||
        parsedValue > std::numeric_limits<int>::max()) {
        return false;
    }
    *outValue = static_cast<int>(parsedValue);
    return true;
}

JsonParser::OptionalInt32Result JsonParser::parseOptionalInt32(
    const char* jsonString, const char* key, int32_t* outValue) {
    if (!jsonString || !key || !outValue) {
        return OptionalInt32Result::Invalid;
    }
    bool keyFound = false;
    const char* valueStart = findJsonValueByKey(jsonString, key, &keyFound);
    if (valueStart == nullptr) {
        return keyFound ? OptionalInt32Result::Invalid : OptionalInt32Result::Missing;
    }
    long parsedValue;
    if (!parseSignedIntegerToken(valueStart, &parsedValue) ||
        parsedValue < std::numeric_limits<int32_t>::min() ||
        parsedValue > std::numeric_limits<int32_t>::max()) {
        return OptionalInt32Result::Invalid;
    }
    *outValue = static_cast<int32_t>(parsedValue);
    return OptionalInt32Result::Valid;
}

bool JsonParser::parseInt32(const char* jsonString, const char* key, int32_t* outValue) {
    return parseOptionalInt32(jsonString, key, outValue) == OptionalInt32Result::Valid;
}

bool JsonParser::parseFloat(const char* jsonString, const char* key, float* outValue) {
    if (!outValue) {
        return false;
    }
    const char* valueStart = findJsonValueByKey(jsonString, key);
    if (valueStart == nullptr) {
        return false;
    }
    const char* tokenEnd;
    if (!parseJsonNumberToken(valueStart, false, &tokenEnd)) {
        return false;
    }
    errno = 0;
    char* conversionEnd;
    const double value = strtod(valueStart, &conversionEnd);
    if (errno == ERANGE || conversionEnd != tokenEnd || !std::isfinite(value) ||
        value < -std::numeric_limits<float>::max() ||
        value > std::numeric_limits<float>::max()) {
        return false;
    }
    *outValue = static_cast<float>(value);
    return true;
}

bool JsonParser::parseBool(const char* jsonString, const char* key, bool* outValue) {
    if (!outValue) {
        return false;
    }
    const char* valueStart = findJsonValueByKey(jsonString, key);
    if (valueStart == nullptr) {
        return false;
    }
    if (matchesJsonLiteral(valueStart, JSON_TRUE_TOKEN, JSON_TRUE_TOKEN_LENGTH)) {
        *outValue = true;
        return true;
    }
    if (matchesJsonLiteral(valueStart, JSON_FALSE_TOKEN, JSON_FALSE_TOKEN_LENGTH)) {
        *outValue = false;
        return true;
    }
    if (*valueStart == '1' && isJsonValueTerminator(valueStart + 1)) {
        *outValue = true;
        return true;
    }
    if (*valueStart == '0' && isJsonValueTerminator(valueStart + 1)) {
        *outValue = false;
        return true;
    }
    return false;
}

bool JsonParser::parseString(const char* jsonString, const char* key, char* outBuffer, size_t bufferSize) {
    if (!outBuffer || bufferSize == 0) {
        return false;
    }
    outBuffer[0] = '\0';
    const char* valueStart = findJsonValueByKey(jsonString, key);
    if (valueStart == nullptr) {
        return false;
    }
    // String value should start with a quote
    if (*valueStart != '"') {
        return false;
    }
    const char* position = valueStart + 1;
    size_t outputLength = 0;
    bool outputTruncated = false;

    while (*position != '\0') {
        uint32_t codePoint;
        if (*position == '"') {
            if (!isJsonValueTerminator(position + 1)) {
                return false;
            }
            outBuffer[outputLength] = '\0';
            return true;
        }

        if (*position == '\\') {
            ++position;
            switch (*position++) {
                case '"': codePoint = '"'; break;
                case '\\': codePoint = '\\'; break;
                case '/': codePoint = '/'; break;
                case 'b': codePoint = '\b'; break;
                case 'f': codePoint = '\f'; break;
                case 'n': codePoint = '\n'; break;
                case 'r': codePoint = '\r'; break;
                case 't': codePoint = '\t'; break;
                case 'u': {
                    uint16_t firstCodeUnit;
                    if (!parseHexQuad(position, &firstCodeUnit)) {
                        return false;
                    }
                    if (firstCodeUnit >= 0xD800 && firstCodeUnit <= 0xDBFF) {
                        if (position[0] != '\\' || position[1] != 'u') {
                            return false;
                        }
                        position += 2;
                        uint16_t secondCodeUnit;
                        if (!parseHexQuad(position, &secondCodeUnit) ||
                            secondCodeUnit < 0xDC00 || secondCodeUnit > 0xDFFF) {
                            return false;
                        }
                        codePoint = 0x10000 +
                                    ((static_cast<uint32_t>(firstCodeUnit) - 0xD800) << 10) +
                                    (static_cast<uint32_t>(secondCodeUnit) - 0xDC00);
                    } else if (firstCodeUnit >= 0xDC00 && firstCodeUnit <= 0xDFFF) {
                        return false;
                    } else {
                        codePoint = firstCodeUnit;
                    }
                    if (codePoint == 0) {
                        return false;
                    }
                    break;
                }
                default:
                    return false;
            }
        } else {
            if (static_cast<unsigned char>(*position) < 0x20 ||
                !readUtf8CodePoint(position, &codePoint)) {
                return false;
            }
        }

        appendUtf8CodePoint(codePoint, outBuffer, bufferSize, &outputLength, &outputTruncated);
        outBuffer[outputLength] = '\0';
    }

    outBuffer[outputLength] = '\0';
    return false;
}
