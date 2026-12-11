/**
 * @file zepl_os_freertos_sync.c
 * @brief FreeRTOS 互斥锁与计数信号量
 *
 * 互斥锁使用带优先级继承的非递归互斥量。全零控制块的反初始化不调用删除。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    互斥锁与信号量
 */

#include <zeplod/zepl_os/zepl_os.h>

/** 对象已初始化。全零控制块不是这个值。 */
#define ZEPL_OS_FR_OBJ_LIVE 1u

int zepl_os_port_mutex_init(zepl_os_mutex_t* mutex) {
    SemaphoreHandle_t handle;

    if (mutex == NULL) {
        return -EINVAL;
    }
    mutex->state = 0u;
    handle = xSemaphoreCreateMutexStatic(&mutex->buffer);
    if (handle == NULL) {
        return -ENOMEM;
    }
    mutex->handle = handle;
    mutex->state = ZEPL_OS_FR_OBJ_LIVE;
    return 0;
}

int zepl_os_port_mutex_deinit(zepl_os_mutex_t* mutex) {
    if (mutex == NULL) {
        return -EINVAL;
    }
    if (mutex->state == 0u) {
        return 0;
    }
    vSemaphoreDelete(mutex->handle);
    mutex->handle = NULL;
    mutex->state = 0u;
    return 0;
}

int zepl_os_port_mutex_lock(zepl_os_mutex_t* mutex, zepl_os_timeout_t timeout) {
    if ((mutex == NULL) || (mutex->state == 0u)) {
        return -EINVAL;
    }
    if (xSemaphoreTake(mutex->handle, timeout) == pdTRUE) {
        return 0;
    }
    return -EAGAIN;
}

int zepl_os_port_mutex_unlock(zepl_os_mutex_t* mutex) {
    if ((mutex == NULL) || (mutex->state == 0u)) {
        return -EINVAL;
    }
    if (xSemaphoreGive(mutex->handle) != pdTRUE) {
        return -EPERM;
    }
    return 0;
}

int zepl_os_port_sem_init(zepl_os_sem_t* sem, unsigned int initial, unsigned int limit) {
    SemaphoreHandle_t handle;

    if ((sem == NULL) || (limit == 0u) || (initial > limit)) {
        return -EINVAL;
    }
    sem->state = 0u;
    handle = xSemaphoreCreateCountingStatic((UBaseType_t) limit, (UBaseType_t) initial, &sem->buffer);
    if (handle == NULL) {
        return -ENOMEM;
    }
    sem->limit = limit;
    sem->handle = handle;
    sem->state = ZEPL_OS_FR_OBJ_LIVE;
    return 0;
}

int zepl_os_port_sem_deinit(zepl_os_sem_t* sem) {
    if (sem == NULL) {
        return -EINVAL;
    }
    if (sem->state == 0u) {
        return 0;
    }
    vSemaphoreDelete(sem->handle);
    sem->handle = NULL;
    sem->state = 0u;
    return 0;
}

void zepl_os_port_sem_give(zepl_os_sem_t* sem) {
    if ((sem == NULL) || (sem->state == 0u)) {
        return;
    }
    (void) xSemaphoreGive(sem->handle);
}

void zepl_os_port_sem_give_from_isr(zepl_os_sem_t* sem) {
    BaseType_t woken = pdFALSE;

    if ((sem == NULL) || (sem->state == 0u)) {
        return;
    }
    if (!zepl_os_is_in_isr()) {
        (void) xSemaphoreGive(sem->handle);
        return;
    }
    (void) xSemaphoreGiveFromISR(sem->handle, &woken);
    portYIELD_FROM_ISR(woken);
}

int zepl_os_port_sem_take(zepl_os_sem_t* sem, zepl_os_timeout_t timeout) {
    if ((sem == NULL) || (sem->state == 0u)) {
        return -EINVAL;
    }
    if (xSemaphoreTake(sem->handle, timeout) == pdTRUE) {
        return 0;
    }
    return -EAGAIN;
}

void zepl_os_port_sem_reset(zepl_os_sem_t* sem) {
    if ((sem == NULL) || (sem->state == 0u)) {
        return;
    }
    while (xSemaphoreTake(sem->handle, 0) == pdTRUE) {
    }
}
