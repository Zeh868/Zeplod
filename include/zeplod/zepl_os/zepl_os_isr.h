/**
 * @file zepl_os_isr.h
 * @brief 中断上下文判断
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    中断判断
 */

#ifndef ZEPL_OS_ISR_H
#define ZEPL_OS_ISR_H

#include "zepl_os_types.h"

/**
 * @brief 当前是否处于硬中断
 *
 * 线程和中断都可调用。
 *
 * @return 处于硬中断为 true
 */
static inline bool zepl_os_is_in_isr(void) {
    return zepl_os_port_is_in_isr();
}

#endif /* ZEPL_OS_ISR_H */
