/**
 * @file zepl_os_time.h
 * @brief 运行时间、截止时间与周期计数
 *
 * 截止时间由超时值算出，调用方不对超时值做算术。周期计数和忙等由能力宏门控。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    时间接口
 */

#ifndef ZEPL_OS_TIME_H
#define ZEPL_OS_TIME_H

#include "zepl_os_types.h"

/**
 * @brief 单调运行时间，单位毫秒
 *
 * @return 启动以来的毫秒数
 */
static inline int64_t zepl_os_uptime_get(void) {
    return zepl_os_port_uptime_get();
}

/**
 * @brief 单调运行时间的低 32 位，单位毫秒
 *
 * @return 毫秒计数的低 32 位
 */
static inline uint32_t zepl_os_uptime_get_32(void) {
    return zepl_os_port_uptime_get_32();
}

/**
 * @brief 由超时值计算绝对截止时间
 *
 * @param timeout 相对超时
 * @return 截止时间
 */
static inline zepl_os_deadline_t zepl_os_deadline_calc(zepl_os_timeout_t timeout) {
    return zepl_os_port_deadline_calc(timeout);
}

/**
 * @brief 把截止时间换回剩余超时
 *
 * @param deadline 截止时间
 * @return 剩余超时
 */
static inline zepl_os_timeout_t zepl_os_deadline_timeout(zepl_os_deadline_t deadline) {
    return zepl_os_port_deadline_timeout(deadline);
}

/**
 * @brief 截止时间是否已经到达
 *
 * @param deadline 截止时间
 * @return 已到达为 true
 */
static inline bool zepl_os_deadline_expired(zepl_os_deadline_t deadline) {
    return zepl_os_port_deadline_expired(deadline);
}

/**
 * @brief 64 位硬件周期计数。仅在 `ZEPL_OS_HAS_CYCLE64` 为 1 时提供。
 *
 * @return 周期计数
 */
static inline uint64_t zepl_os_cycle_get_64(void) {
    return zepl_os_port_cycle_get_64();
}

/**
 * @brief 每秒硬件周期数
 *
 * @return 频率，单位 Hz
 */
static inline uint32_t zepl_os_hw_cycles_per_sec(void) {
    return zepl_os_port_hw_cycles_per_sec();
}

/**
 * @brief 忙等若干微秒。仅在 `ZEPL_OS_HAS_BUSY_WAIT` 为 1 时提供。
 *
 * @param usec 微秒
 */
static inline void zepl_os_busy_wait(uint32_t usec) {
    zepl_os_port_busy_wait(usec);
}

#endif /* ZEPL_OS_TIME_H */
