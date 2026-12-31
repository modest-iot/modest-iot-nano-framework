#ifndef MODEST_IOT_TEST_FREERTOS_SEMPHR_H
#define MODEST_IOT_TEST_FREERTOS_SEMPHR_H

#include "freertos/FreeRTOS.h"

struct FakeSemaphore;
typedef FakeSemaphore* SemaphoreHandle_t;

SemaphoreHandle_t xSemaphoreCreateBinary();
BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t ticksToWait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore);
void vSemaphoreDelete(SemaphoreHandle_t semaphore);

#endif // MODEST_IOT_TEST_FREERTOS_SEMPHR_H