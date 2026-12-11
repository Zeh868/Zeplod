/**
 * @file zepl_os_freertos_time.c
 * @brief FreeRTOS 软件定时器
 *
 * 周期为不等待时创建单次定时器，否则创建自动重载定时器。
 * 全零控制块的反初始化不调用 xTimerDelete。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    软件定时器
 */

#include <zeplod/zepl_os/zepl_os.h>

/** 对象已初始化。全零控制块不是这个值。 */
#define ZEPL_OS_FR_OBJ_LIVE 1u

/**
 * @brief 定时器守护任务里的到期回调。
 */
static void zepl_os_fr_timer_cb(TimerHandle_t handle) {
    zepl_os_timer_t* timer = pvTimerGetTimerID(handle);

    if ((timer != NULL) && (timer->expiry != NULL)) {
        timer->expiry(timer);
    }
}

/**
 * @brief 按重载模式准备定时器并启动。模式变化时重建。
 */
static int zepl_os_fr_timer_arm(zepl_os_timer_t* timer, TickType_t ticks, BaseType_t reload) {
    if (ticks == 0u) {
        ticks = 1u;
    }

    if ((timer->handle != NULL) && (timer->reload == (uint8_t) reload)) {
        if (xTimerChangePeriod(timer->handle, ticks, portMAX_DELAY) != pdPASS) {
            return -EIO;
        }
        return 0;
    }

    if (timer->handle != NULL) {
        if (xTimerDelete(timer->handle, portMAX_DELAY) != pdPASS) {
            return -EIO;
        }
        timer->handle = NULL;
    }

    timer->handle = xTimerCreateStatic("zepl", ticks, reload, timer, zepl_os_fr_timer_cb, &timer->buffer);
    if (timer->handle == NULL) {
        return -ENOMEM;
    }
    timer->reload = (uint8_t) reload;
    if (xTimerStart(timer->handle, portMAX_DELAY) != pdPASS) {
        return -EIO;
    }
    return 0;
}

int zepl_os_port_timer_init(zepl_os_timer_t* timer, zepl_os_timer_expiry_fn expiry, zepl_os_timer_stop_fn stop) {
    if (timer == NULL) {
        return -EINVAL;
    }
    timer->handle = NULL;
    timer->expiry = expiry;
    timer->stop = stop;
    timer->reload = 0u;
    timer->state = ZEPL_OS_FR_OBJ_LIVE;
    return 0;
}

int zepl_os_port_timer_deinit(zepl_os_timer_t* timer) {
    if (timer == NULL) {
        return -EINVAL;
    }
    if (timer->state == 0u) {
        return 0;
    }
    if (timer->handle != NULL) {
        if (xTimerDelete(timer->handle, portMAX_DELAY) != pdPASS) {
            return -EIO;
        }
        timer->handle = NULL;
    }
    timer->expiry = NULL;
    timer->stop = NULL;
    timer->state = 0u;
    return 0;
}

int zepl_os_port_timer_start(zepl_os_timer_t* timer, zepl_os_timeout_t duration, zepl_os_timeout_t period) {
    BaseType_t reload;
    TickType_t ticks;

    if ((timer == NULL) || (timer->state == 0u)) {
        return -EINVAL;
    }
    reload = (period == ZEPL_OS_NO_WAIT) ? pdFALSE : pdTRUE;
    ticks = reload ? period : duration;
    return zepl_os_fr_timer_arm(timer, ticks, reload);
}

int zepl_os_port_timer_stop(zepl_os_timer_t* timer) {
    if ((timer == NULL) || (timer->state == 0u)) {
        return -EINVAL;
    }
    if (timer->handle != NULL) {
        if (xTimerStop(timer->handle, portMAX_DELAY) != pdPASS) {
            return -EIO;
        }
    }
    if (timer->stop != NULL) {
        timer->stop(timer);
    }
    return 0;
}
