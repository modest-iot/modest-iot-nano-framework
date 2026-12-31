#ifndef MODEST_IOT_TEST_FREERTOS_H
#define MODEST_IOT_TEST_FREERTOS_H

#include <cstdint>

typedef std::uint32_t TickType_t;
typedef unsigned int UBaseType_t;
typedef int BaseType_t;

struct FakeTask;
typedef FakeTask* TaskHandle_t;

constexpr BaseType_t pdTRUE = 1;
constexpr BaseType_t pdFALSE = 0;
constexpr BaseType_t pdPASS = 1;
constexpr BaseType_t pdFAIL = 0;
constexpr UBaseType_t tskIDLE_PRIORITY = 0;
constexpr TickType_t portMAX_DELAY = UINT32_MAX;
constexpr TickType_t portTICK_PERIOD_MS = 10;

#define pdMS_TO_TICKS(milliseconds) ((milliseconds) / portTICK_PERIOD_MS)

#endif // MODEST_IOT_TEST_FREERTOS_H