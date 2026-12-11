/**
 * @file zepl_os_port.h
 * @brief 按编译开关选择 OSAL port
 *
 * 未指定其他 port 时使用默认 port。平台符号只出现在对应 port 目录中。
 * @author zeh
 * @version 1.1
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.1     zeh    增加 FreeRTOS 与 Zephyr 对照分支
 * 2026-12-06 1.0     zeh    默认 port 选择
 */

#ifndef ZEPL_OS_PORT_H
#define ZEPL_OS_PORT_H

#if defined(ZEPL_OS_PORT_FREERTOS)
#include "freertos/zepl_os_freertos.h"
#elif defined(ZEPL_OS_PORT_RTTHREAD)
#include "rtthread/zepl_os_rtthread.h"
#elif defined(ZEPL_OS_PORT_ZEPHYR_COMMON)
#include "zephyr/zepl_os_zephyr_common.h"
#else
#include "zephyr/zepl_os_zephyr.h"
#endif

#endif /* ZEPL_OS_PORT_H */
