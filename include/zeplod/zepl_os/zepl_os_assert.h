/**
 * @file zepl_os_assert.h
 * @brief 编译期与运行期断言
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    断言宏
 */

#ifndef ZEPL_OS_ASSERT_H
#define ZEPL_OS_ASSERT_H

#include "zepl_os_types.h"

/** 编译期断言。`msg` 是字符串说明。 */
#define ZEPL_BUILD_ASSERT(cond, msg) ZEPL_OS_PORT_BUILD_ASSERT(cond, msg)
/** 运行期断言，失败时带说明。 */
#define ZEPL_ASSERT(cond, msg)       ZEPL_OS_PORT_ASSERT(cond, msg)
/** 运行期断言，失败时不带说明。 */
#define ZEPL_ASSERT_NO_MSG(cond)     ZEPL_OS_PORT_ASSERT_NO_MSG(cond)

#endif /* ZEPL_OS_ASSERT_H */
