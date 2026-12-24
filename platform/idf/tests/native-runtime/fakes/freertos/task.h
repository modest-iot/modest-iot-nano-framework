#ifndef MODEST_IOT_TEST_FREERTOS_TASK_H
#define MODEST_IOT_TEST_FREERTOS_TASK_H

#include "freertos/FreeRTOS.h"

typedef void (*TaskFunction_t)(void* context);

BaseType_t xTaskCreate(TaskFunction_t taskFunction, const char* name, std::uint32_t stackDepth,
                       void* context, UBaseType_t priority, TaskHandle_t* createdTask);
TaskHandle_t xTaskGetCurrentTaskHandle();
BaseType_t xTaskNotifyGive(TaskHandle_t task);
std::uint32_t ulTaskNotifyTake(BaseType_t clearCountOnExit, TickType_t ticksToWait);
void vTaskDelete(TaskHandle_t task);

#endif // MODEST_IOT_TEST_FREERTOS_TASK_H