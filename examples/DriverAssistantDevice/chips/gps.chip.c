#include "wokwi-api.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uart_dev_t uart;
    timer_t timer;
} gps_state_t;

static void transmitNmeaSentences(void* userData) {
    gps_state_t* gps = (gps_state_t*)userData;
    static const uint8_t nmeaSentences[] =
        "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,\r\n"
        "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,,,A\r\n";

    uart_write(gps->uart, nmeaSentences, sizeof(nmeaSentences) - 1);
}

void chip_init(void) {
    gps_state_t* gps = (gps_state_t*)calloc(1, sizeof(gps_state_t));
    const uart_config_t uartConfig = {
        .tx = pin_init("TX", INPUT_PULLUP),
        .rx = NO_PIN,
        .baud_rate = 9600,
        .user_data = gps,
    };
    gps->uart = uart_init(&uartConfig);

    const timer_config_t timerConfig = {
        .callback = transmitNmeaSentences,
        .user_data = gps,
    };
    gps->timer = timer_init(&timerConfig);

    transmitNmeaSentences(gps);
    timer_start(gps->timer, 1000000, true);
}