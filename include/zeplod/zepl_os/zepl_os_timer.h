/**
 * @file zepl_os_timer.h
 * @brief 定时器
 *
 * 到期回调可能运行在硬中断，也可能运行在定时器线程。回调里禁止阻塞、禁止获取互斥锁。
 * `ZEPL_OS_TIMER_RUNS_IN_ISR` 为 1 表示回调在硬中断里运行。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    定时器接口
 */

#ifndef ZEPL_OS_TIMER_H
#define ZEPL_OS_TIMER_H

#include "zepl_os_types.h"

/**
 * @brief 初始化定时器
 *
 * @param timer 控制块，不可为 NULL
 * @param expiry 到期回调，可为 NULL
 * @param stop 停止回调，可为 NULL
 * @return 成功
 */
static inline int zepl_os_timer_init(zepl_os_timer_t* timer, zepl_os_timer_expiry_fn expiry,
                                     zepl_os_timer_stop_fn stop) {
    return zepl_os_port_timer_init(timer, expiry, stop);
}

/**
 * @brief 反初始化定时器
 *
 * 对全零控制块为空操作。调用前应先停止。
 *
 * @param timer 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_timer_deinit(zepl_os_timer_t* timer) {
    return zepl_os_port_timer_deinit(timer);
}

/**
 * @brief 启动定时器
 *
 * @param timer 控制块，不可为 NULL
 * @param duration 首次到期
 * @param period 周期；不等待表示单次
 * @return 成功
 */
static inline int zepl_os_timer_start(zepl_os_timer_t* timer, zepl_os_timeout_t duration, zepl_os_timeout_t period) {
    return zepl_os_port_timer_start(timer, duration, period);
}

/**
 * @brief 停止定时器
 *
 * @param timer 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_timer_stop(zepl_os_timer_t* timer) {
    return zepl_os_port_timer_stop(timer);
}

#endif /* ZEPL_OS_TIMER_H */
