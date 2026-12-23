#ifndef RTOS64_H
#define RTOS64_H

#include <stdint.h>

/* FreeRTOS-compatible types & API for Tegra X1 Cortex-A57 EL3 */
typedef uint32_t TickType_t;
typedef uint32_t UBaseType_t;
typedef int32_t  BaseType_t;
typedef void (*TaskFunction_t)(void *pvParameters);

#define pdTRUE   1
#define pdFALSE  0
#define pdPASS   pdTRUE
#define pdFAIL   pdFALSE

#define configTICK_RATE_HZ  100u
#define portMAX_DELAY       0xFFFFFFFFu

typedef struct TCB_t *TaskHandle_t;
typedef struct Semaphore_t *SemaphoreHandle_t;

BaseType_t xTaskCreate(TaskFunction_t pxTaskCode,
                       const char *pcName,
                       uint32_t usStackWords,
                       void *pvParameters,
                       UBaseType_t uxPriority,
                       TaskHandle_t *pxCreatedTask);

void vTaskStartScheduler(void);
void vTaskDelay(TickType_t xTicksToDelay);
void taskYIELD(void);
TickType_t xTaskGetTickCount(void);
uint32_t uxTaskGetContextSwitches(void);

SemaphoreHandle_t xSemaphoreCreateBinary(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t xSemaphore, TickType_t xTicksToWait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t xSemaphore);

#endif /* RTOS64_H */

