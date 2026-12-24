#ifndef RTOS64_H
#define RTOS64_H

#include <stdint.h>

typedef uint32_t TickType_t;
typedef uint32_t UBaseType_t;
typedef int32_t  BaseType_t;
typedef void (*TaskFunction_t)(void *);

typedef struct TCB_t *TaskHandle_t;
typedef struct Semaphore_t *SemaphoreHandle_t;

#define pdTRUE              1
#define pdFALSE             0
#define pdPASS              1
#define pdFAIL              0
#define portMAX_DELAY       0xFFFFFFFFu
#define configTICK_RATE_HZ  100u
#define RTOS_MAX_CORES      4u
#define tskCORE_ANY         0xFu

BaseType_t xTaskCreate(TaskFunction_t pxTaskCode,
                       const char *pcName,
                       uint32_t usStackWords,
                       void *pvParameters,
                       UBaseType_t uxPriority,
                       TaskHandle_t *pxCreatedTask);

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t pxTaskCode,
                                   const char *pcName,
                                   uint32_t usStackWords,
                                   void *pvParameters,
                                   UBaseType_t uxPriority,
                                   TaskHandle_t *pxCreatedTask,
                                   uint32_t uxCoreMask);

void vTaskStartScheduler(void);
void secondary_rtos_main(uint32_t core_id);
void taskYIELD(void);
void vTaskDelay(TickType_t xTicksToDelay);
TickType_t xTaskGetTickCount(void);
uint32_t uxTaskGetContextSwitches(void);
uint32_t uxTaskGetCoreContextSwitches(uint32_t core_id);
uint32_t uxTaskGetCoreId(void);

void rtos_spin_lock(volatile uint32_t *lock);
void rtos_spin_unlock(volatile uint32_t *lock);

SemaphoreHandle_t xSemaphoreCreateBinary(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t xSemaphore, TickType_t xTicksToWait);
BaseType_t xSemaphoreGive(SemaphoreHandle_t xSemaphore);

#endif

