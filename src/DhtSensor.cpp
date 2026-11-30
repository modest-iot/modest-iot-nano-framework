/**
 * @file DhtSensor.cpp
 * @brief Implements DHT sampling with native single-wire protocol.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "DhtSensor.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "freertos/FreeRTOS.h"
#endif

DhtSensor::DhtSensor(const int signalGpioPin, const uint8_t dhtModelType, EventHandler* parentHandler)
    : Sensor(signalGpioPin, parentHandler),
      dhtModelType(dhtModelType),
      cachedTemperatureInCelsius(-999.0f),
      cachedRelativeHumidityInPercentage(-999.0f)
{
    pinMode(pin, INPUT_PULLUP);
}

void DhtSensor::sendStartSignal() {
    // MCU pulls the data line LOW to initiate communication
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    delayMicroseconds(dhtModelType == SENSOR_MODEL_DHT11
            ? DHT11_START_SIGNAL_LOW_TIME_IN_MICROSECONDS
            : DHT22_START_SIGNAL_LOW_TIME_IN_MICROSECONDS);

    // Release the bus immediately; the sensor starts its response after this rising edge.
    pinMode(pin, INPUT_PULLUP);
}

bool DhtSensor::readResponse(uint8_t* data) {
#if defined(ARDUINO_ARCH_ESP32)
    static portMUX_TYPE dhtReadMux = portMUX_INITIALIZER_UNLOCKED;
    portENTER_CRITICAL(&dhtReadMux);
#endif

    // The response delay, response pulses, and data frame must be captured without task preemption.
    const bool success = waitForPinLevel(LOW) && waitForPinLevel(HIGH) && readData(data);

#if defined(ARDUINO_ARCH_ESP32)
    portEXIT_CRITICAL(&dhtReadMux);
#endif
    return success;
}

bool DhtSensor::waitForPinLevel(const int level) const {
    const unsigned long start = micros();
    while (digitalRead(pin) != level) {
        if (micros() - start >= DHT_BIT_TIMEOUT_IN_MICROSECONDS) {
            return false;
        }
    }
    return true;
}

bool DhtSensor::readBit(uint8_t& bitValue) {
    // Wait for the start of the bit's HIGH pulse.
    if (!waitForPinLevel(LOW)) {
        return false;
    }
    if (!waitForPinLevel(HIGH)) {
        return false;
    }

    // The sample point separates the maximum zero pulse from the minimum one pulse.
    delayMicroseconds(DHT_BIT_SAMPLE_TIME_IN_MICROSECONDS);
    bitValue = digitalRead(pin) == HIGH ? 1 : 0;
    return true;
}

bool DhtSensor::readData(uint8_t* data) {
    for (uint8_t byteIndex = 0; byteIndex < DHT_DATA_BYTE_COUNT; ++byteIndex) {
        uint8_t byteValue = 0;
        for (uint8_t bitIndex = 0; bitIndex < 8; ++bitIndex) {
            uint8_t bitValue = 0;
            if (!readBit(bitValue)) {
                return false;
            }
            byteValue = (byteValue << 1) | bitValue;
        }
        data[byteIndex] = byteValue;
    }
    return true;
}

bool DhtSensor::validateChecksum(const uint8_t* data) {
    const uint8_t checksum = static_cast<uint8_t>(
            data[DHT_HUMIDITY_HIGH_BYTE_INDEX] +
            data[DHT_HUMIDITY_LOW_BYTE_INDEX] +
            data[DHT_TEMPERATURE_HIGH_BYTE_INDEX] +
            data[DHT_TEMPERATURE_LOW_BYTE_INDEX]);
    return checksum == data[DHT_CHECKSUM_BYTE_INDEX];
}

void DhtSensor::processEvent(Event& event) {
    if (event.identifier == MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) {
        uint8_t rawData[DHT_DATA_BYTE_COUNT] = {};

        sendStartSignal();
        if (!readResponse(rawData) || !validateChecksum(rawData)) {
            reportReadFailure(event);
            if (event.identifier != Sensor::SENSOR_FAULT_EVENT_IDENTIFIER) {
                event.identifier = SENSOR_ERROR_SUPPRESSION_IDENTIFIER;
            }
            return;
        }

        // Parse humidity and temperature based on sensor model
        const float rawHumidity = static_cast<float>(
                (rawData[DHT_HUMIDITY_HIGH_BYTE_INDEX] << 8) | rawData[DHT_HUMIDITY_LOW_BYTE_INDEX]);
        const uint8_t rawTemperatureHighByte = rawData[DHT_TEMPERATURE_HIGH_BYTE_INDEX];
        const uint16_t rawTemperatureMagnitude = static_cast<uint16_t>(
                (static_cast<uint16_t>(rawTemperatureHighByte & DHT_TEMPERATURE_MAGNITUDE_MASK) << 8) |
                rawData[DHT_TEMPERATURE_LOW_BYTE_INDEX]);
        const bool temperatureIsNegative = (rawTemperatureHighByte & DHT_TEMPERATURE_SIGN_MASK) != 0;

        // DHT22/DHT21 return values × 10 (one decimal place); DHT11 returns integer values
        const float humidity = (dhtModelType == SENSOR_MODEL_DHT11)
                ? static_cast<float>(rawData[DHT_HUMIDITY_HIGH_BYTE_INDEX])
                : rawHumidity / 10.0f;
        const float temperature = (dhtModelType == SENSOR_MODEL_DHT11)
                ? static_cast<float>(rawTemperatureHighByte)
                : (temperatureIsNegative ? -static_cast<float>(rawTemperatureMagnitude)
                                         : static_cast<float>(rawTemperatureMagnitude)) / 10.0f;

        if (temperature == cachedTemperatureInCelsius && humidity == cachedRelativeHumidityInPercentage) {
            reportReadSuccess(event);
            event.identifier = SENSOR_ERROR_SUPPRESSION_IDENTIFIER;
            return;
        }

        reportReadSuccess(event);
        cachedTemperatureInCelsius = temperature;
        cachedRelativeHumidityInPercentage = humidity;
        event = Event(DATA_READ_EVENT_IDENTIFIER, pin);
    }
}

float DhtSensor::getTemperatureInCelsius() const { return cachedTemperatureInCelsius; }
float DhtSensor::getRelativeHumidityInPercentage() const { return cachedRelativeHumidityInPercentage; }

uint32_t DhtSensor::minimumSamplingIntervalFor(const uint8_t dhtModelType) {
    if (dhtModelType == SENSOR_MODEL_DHT11) {
        return DHT11_MINIMUM_SAMPLING_INTERVAL_IN_MILLISECONDS;
    }
    // DHT22, DHT21, AM2301 all have 2000 ms minimum
    return DHT22_MINIMUM_SAMPLING_INTERVAL_IN_MILLISECONDS;
}

uint32_t DhtSensor::getDefaultSamplingIntervalInMilliseconds() const {
    return DEFAULT_SAMPLING_INTERVAL_IN_MILLISECONDS;
}

uint32_t DhtSensor::getMinimalSamplingIntervalInMilliseconds() const {
    return minimumSamplingIntervalFor(dhtModelType);
}
