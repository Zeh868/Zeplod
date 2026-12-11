/**
 * @file FreeRTOSConfig.h
 * @brief POSIX 宿主上的 FreeRTOS 配置
 *
 * V11.3.3 在 configKERNEL_PROVIDED_STATIC_MEMORY 为 1 且未使用 MPU 时，
 * 由 tasks.c 提供空闲任务和定时器任务的静态内存，本文件不再定义这两个钩子。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    POSIX 静态分配配置
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include <stdio.h>
#include <stdlib.h>

#define configUSE_PREEMPTION                      1
#define configUSE_IDLE_HOOK                       0
#define configUSE_TICK_HOOK                       0
#define configUSE_TIMERS                          1
#define configUSE_MUTEXES                         1
#define configUSE_RECURSIVE_MUTEXES               0
#define configUSE_COUNTING_SEMAPHORES             1
#define configUSE_16_BIT_TICKS                    0
#define configUSE_PORT_OPTIMISED_TASK_SELECTION   0
#define configUSE_TIME_SLICING                    1
#define configIDLE_SHOULD_YIELD                   1
#define configUSE_TASK_NOTIFICATIONS              1
#define configUSE_TRACE_FACILITY                  0
#define configUSE_POSIX_ERRNO                     0
#define configCHECK_FOR_STACK_OVERFLOW            0
#define configUSE_MALLOC_FAILED_HOOK              0
#define configQUEUE_REGISTRY_SIZE                 0
#define configSUPPORT_STATIC_ALLOCATION           1
#define configSUPPORT_DYNAMIC_ALLOCATION          1
#define configKERNEL_PROVIDED_STATIC_MEMORY       1
#define configUSE_LIST_DATA_INTEGRITY_CHECK_BYTES 0

#define configCPU_CLOCK_HZ                        1000000000
#define configTICK_RATE_HZ                        1000
#define configMAX_PRIORITIES                      8
#define configMINIMAL_STACK_SIZE                  128
#define configTIMER_TASK_STACK_DEPTH              256
#define configMAX_TASK_NAME_LEN                   16
#define configTIMER_TASK_PRIORITY                 (configMAX_PRIORITIES - 1)
#define configTIMER_QUEUE_LENGTH                  16
#define configTOTAL_HEAP_SIZE                     (64 * 1024)

#define INCLUDE_vTaskDelete                       1
#define INCLUDE_vTaskDelay                        1
#define INCLUDE_vTaskSuspend                      1
#define INCLUDE_xTaskGetCurrentTaskHandle         1
#define INCLUDE_xTaskGetSchedulerState            1
#define INCLUDE_pcTaskGetName                     1

#define configASSERT(x)                                                                                                \
    do {                                                                                                               \
        if ((x) == 0) {                                                                                                \
            fprintf(stderr, "FreeRTOS assert %s:%d %s\n", __FILE__, __LINE__, #x);                                     \
            abort();                                                                                                   \
        }                                                                                                              \
    } while (0)

#endif /* FREERTOS_CONFIG_H */
