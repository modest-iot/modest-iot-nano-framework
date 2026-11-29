/**
 * @file neo-6m.chip.c
 * @brief Implements a Wokwi NEO-6M GPS simulator that transmits a repeating NMEA route.
 * @details The simulated receiver sends GGA/RMC fix pairs over a 9600-baud UART.
 *          Each route point is repeated for two seconds to accommodate the sketch's
 *          one-second GPS sampling interval.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-29
 * @version 1.0
 */

#include "wokwi-api.h"
#include <stdint.h>
#include <string.h>

/**
 * @brief Holds the runtime state of the simulated GPS receiver.
 */
typedef struct {
    uart_dev_t uart; ///< UART device used to transmit NMEA data.
    timer_t timer; ///< Periodic timer that advances the simulated GPS output.
    uint8_t trackIndex; ///< Index of the current route point in `GPS_SIMULATED_NMEA_ROUTE`.
    uint8_t transmissionsAtCurrentPoint; ///< Number of sends for the current route point.
} GpsState;

static GpsState gps;

enum {
    GPS_UART_BAUD_RATE = 9600,
    GPS_UART_TRANSMISSION_INTERVAL_IN_MICROSECONDS = 500000,
    GPS_ROUTE_POINT_HOLD_DURATION_IN_MICROSECONDS = 2000000,
    GPS_NMEA_SENTENCE_PAIR_BUFFER_SIZE_IN_BYTES = 160,
    GPS_TRANSMISSIONS_PER_TRACK_POINT =
        GPS_ROUTE_POINT_HOLD_DURATION_IN_MICROSECONDS / GPS_UART_TRANSMISSION_INTERVAL_IN_MICROSECONDS,
};

static const char GPS_UART_TX_PIN_NAME[] = "TX";
static const char GPS_UART_RX_PIN_NAME[] = "RX";

/**
 * @brief Six repeating simulated GPS fixes, each containing a GGA/RMC sentence pair.
 * @details Each string includes its NMEA checksum and CRLF terminators. The RMC
 *          sentence supplies position and speed while GGA supplies fix and altitude data.
 */
static uint8_t GPS_SIMULATED_NMEA_ROUTE[][GPS_NMEA_SENTENCE_PAIR_BUFFER_SIZE_IN_BYTES] = {
    "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n"
    "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,,,A*7C\r\n",
    "$GPGGA,123523,4807.050,N,01131.020,E,1,09,0.8,545.8,M,46.9,M,,*4E\r\n"
    "$GPRMC,123523,A,4807.050,N,01131.020,E,015.0,090.0,230394,,,A*78\r\n",
    "$GPGGA,123527,4807.060,N,01131.030,E,1,09,0.7,546.2,M,46.9,M,,*4E\r\n"
    "$GPRMC,123527,A,4807.060,N,01131.030,E,008.5,102.0,230394,,,A*7D\r\n",
    "$GPGGA,123531,4807.100,N,01131.050,E,1,10,0.6,547.2,M,46.9,M,,*40\r\n"
    "$GPRMC,123531,A,4807.100,N,01131.050,E,032.0,115.0,230394,,,A*71\r\n",
    "$GPGGA,123535,4807.100,N,01131.050,E,1,10,0.8,547.8,M,46.9,M,,*40\r\n"
    "$GPRMC,123535,A,4807.100,N,01131.050,E,000.0,180.0,230394,,,A*78\r\n",
    "$GPGGA,123539,4807.105,N,01131.055,E,1,09,1.0,547.5,M,46.9,M,,*40\r\n"
    "$GPRMC,123539,A,4807.105,N,01131.055,E,005.0,250.0,230394,,,A*7F\r\n",
};

/**
 * @brief Transmits the current route point and advances the route after its hold period.
 * @param userData Pointer to the GPS state initialized by `chip_init`.
 */
static void transmitNmeaSentences(void* userData) {
    GpsState* gpsState = (GpsState*)userData;
    const uint8_t trackPointCount = sizeof(GPS_SIMULATED_NMEA_ROUTE) / sizeof(GPS_SIMULATED_NMEA_ROUTE[0]);
    uint8_t* sentencePair = GPS_SIMULATED_NMEA_ROUTE[gpsState->trackIndex];

    uart_write(gpsState->uart, sentencePair, strlen((const char*)sentencePair));

    if (++gpsState->transmissionsAtCurrentPoint >= GPS_TRANSMISSIONS_PER_TRACK_POINT) {
        gpsState->transmissionsAtCurrentPoint -= GPS_TRANSMISSIONS_PER_TRACK_POINT;
        ++gpsState->trackIndex;
        gpsState->trackIndex %= trackPointCount;
    }
}

/**
 * @brief Initializes the GPS UART and starts its repeating NMEA route transmission.
 * @details Sends the first fix immediately, then transmits every 500 ms. The RX pin
 *          is exposed and initialized to mirror a physical UART connection; this
 *          simulation currently uses the UART only for GPS-to-ESP32 transmission.
 */
void chip_init(void) {
    const uart_config_t uartConfiguration = {
        .tx = pin_init(GPS_UART_TX_PIN_NAME, INPUT_PULLUP),
        .rx = pin_init(GPS_UART_RX_PIN_NAME, INPUT_PULLUP),
        .baud_rate = GPS_UART_BAUD_RATE,
        .user_data = &gps,
    };
    gps.uart = uart_init(&uartConfiguration);

    const timer_config_t timerConfiguration = {
        .callback = transmitNmeaSentences,
        .user_data = &gps,
    };
    gps.timer = timer_init(&timerConfiguration);

    // Keep each fix on the UART for two seconds so the one-second sampler can read it.
    transmitNmeaSentences(&gps);
    timer_start(gps.timer, GPS_UART_TRANSMISSION_INTERVAL_IN_MICROSECONDS, true);
}
