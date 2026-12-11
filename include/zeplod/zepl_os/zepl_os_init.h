/**
 * @file zepl_os_init.h
 * @brief 启动期初始化登记
 *
 * 优先级数值小者先执行。默认 port 在内核后阶段调用登记函数。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    初始化宏
 */

#ifndef ZEPL_OS_INIT_H
#define ZEPL_OS_INIT_H

#include "zepl_os_types.h"

/** 登记启动函数。`fn` 返回 0 表示成功，`prio` 小者先执行。 */
#define ZEPL_INIT_DEFINE(fn, prio) ZEPL_OS_PORT_INIT_DEFINE(fn, prio)

#endif /* ZEPL_OS_INIT_H */
