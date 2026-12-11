/**
 * @file zepl_os_types.h
 * @brief OSAL 公共类型、错误码兜底与超时值
 *
 * 先包含标准 errno，再为宿主可能缺少的错误码提供数值兜底。超时值只能用本文件的宏构造，
 * 不做算术。对象控制块的具体布局由当前 port 定义。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    错误码兜底与超时宏
 */

#ifndef ZEPL_OS_TYPES_H
#define ZEPL_OS_TYPES_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef ENOMSG
#define ENOMSG 42
#endif
#ifndef EDEADLK
#define EDEADLK 35
#endif
#ifndef ENOTSUP
#define ENOTSUP 95
#endif
#ifndef ECANCELED
#define ECANCELED 125
#endif
#ifndef EALREADY
#define EALREADY 114
#endif
#ifndef ESHUTDOWN
#define ESHUTDOWN 108
#endif

#include "port/zepl_os_port.h"

/** 不等待。任何非零超时都不得与它相等。 */
#define ZEPL_OS_NO_WAIT          ZEPL_OS_PORT_NO_WAIT
/** 永久等待。创建线程时表示先挂起，直到显式启动。 */
#define ZEPL_OS_FOREVER          ZEPL_OS_PORT_FOREVER
/** 由毫秒构造超时值。非零值至少对应一个 tick。 */
#define ZEPL_OS_MS(ms)           ZEPL_OS_PORT_MS(ms)
/** 由秒构造超时值。 */
#define ZEPL_OS_SEC(sec)         ZEPL_OS_PORT_SEC(sec)
/** 判断两个超时值是否相同。 */
#define ZEPL_OS_TIMEOUT_EQ(a, b) ZEPL_OS_PORT_TIMEOUT_EQ((a), (b))

#endif /* ZEPL_OS_TYPES_H */
