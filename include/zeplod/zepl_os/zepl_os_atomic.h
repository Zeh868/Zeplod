/**
 * @file zepl_os_atomic.h
 * @brief 原子操作
 *
 * 对象至少 32 位。比较并交换按值传入期望旧值，不回写该参数。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    原子接口
 */

#ifndef ZEPL_OS_ATOMIC_H
#define ZEPL_OS_ATOMIC_H

#include "zepl_os_types.h"

/**
 * @brief 读原子值
 *
 * @param target 原子对象，不可为 NULL
 * @return 当前值
 */
static inline zepl_os_atomic_val_t zepl_os_atomic_get(const zepl_os_atomic_t* target) {
    return zepl_os_port_atomic_get(target);
}

/**
 * @brief 写入并返回旧值
 *
 * @param target 原子对象，不可为 NULL
 * @param value 新值
 * @return 写入前的值
 */
static inline zepl_os_atomic_val_t zepl_os_atomic_set(zepl_os_atomic_t* target, zepl_os_atomic_val_t value) {
    return zepl_os_port_atomic_set(target, value);
}

/**
 * @brief 加一并返回旧值
 *
 * @param target 原子对象，不可为 NULL
 * @return 增加前的值
 */
static inline zepl_os_atomic_val_t zepl_os_atomic_inc(zepl_os_atomic_t* target) {
    return zepl_os_port_atomic_inc(target);
}

/**
 * @brief 减一并返回旧值
 *
 * @param target 原子对象，不可为 NULL
 * @return 减少前的值
 */
static inline zepl_os_atomic_val_t zepl_os_atomic_dec(zepl_os_atomic_t* target) {
    return zepl_os_port_atomic_dec(target);
}

/**
 * @brief 加上 value 并返回旧值
 *
 * @param target 原子对象，不可为 NULL
 * @param value 加数
 * @return 相加前的值
 */
static inline zepl_os_atomic_val_t zepl_os_atomic_add(zepl_os_atomic_t* target, zepl_os_atomic_val_t value) {
    return zepl_os_port_atomic_add(target, value);
}

/**
 * @brief 清零并返回旧值
 *
 * @param target 原子对象，不可为 NULL
 * @return 清零前的值
 */
static inline zepl_os_atomic_val_t zepl_os_atomic_clear(zepl_os_atomic_t* target) {
    return zepl_os_port_atomic_clear(target);
}

/**
 * @brief 比较并交换
 *
 * @param target 原子对象，不可为 NULL
 * @param old_val 期望的旧值，按值传入，不回写
 * @param new_val 交换成功时写入的新值
 * @return 交换成功为 true
 */
static inline bool zepl_os_atomic_cas(zepl_os_atomic_t* target, zepl_os_atomic_val_t old_val,
                                      zepl_os_atomic_val_t new_val) {
    return zepl_os_port_atomic_cas(target, old_val, new_val);
}

/**
 * @brief 测试并把某一位置 1
 *
 * @param target 原子对象，不可为 NULL
 * @param bit 位序号，从 0 起
 * @return 该位原先为 1 时返回 true
 */
static inline bool zepl_os_atomic_test_and_set_bit(zepl_os_atomic_t* target, int bit) {
    return zepl_os_port_atomic_test_and_set_bit(target, bit);
}

/**
 * @brief 把某一位清 0
 *
 * @param target 原子对象，不可为 NULL
 * @param bit 位序号，从 0 起
 */
static inline void zepl_os_atomic_clear_bit(zepl_os_atomic_t* target, int bit) {
    zepl_os_port_atomic_clear_bit(target, bit);
}

#endif /* ZEPL_OS_ATOMIC_H */
