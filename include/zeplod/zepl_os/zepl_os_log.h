/**
 * @file zepl_os_log.h
 * @brief 日志登记与输出
 *
 * 级别参数必须保留。只给模块名时，默认 port 展开为单参数登记。
 * 输出宏可在中断里调用且不阻塞。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    日志宏
 */

#ifndef ZEPL_OS_LOG_H
#define ZEPL_OS_LOG_H

#include "zepl_os_types.h"

/** 登记本文件的日志模块。可传模块名，或模块名加级别。 */
#define ZEPL_LOG_MODULE_REGISTER(...) ZEPL_OS_PORT_LOG_MODULE_REGISTER(__VA_ARGS__)
/** 声明其他文件登记过的日志模块。 */
#define ZEPL_LOG_MODULE_DECLARE(...)  ZEPL_OS_PORT_LOG_MODULE_DECLARE(__VA_ARGS__)

/** 错误级别。 */
#define ZEPL_LOG_LEVEL_ERR            ZEPL_OS_PORT_LOG_LEVEL_ERR
/** 警告级别。 */
#define ZEPL_LOG_LEVEL_WRN            ZEPL_OS_PORT_LOG_LEVEL_WRN
/** 信息级别。 */
#define ZEPL_LOG_LEVEL_INF            ZEPL_OS_PORT_LOG_LEVEL_INF
/** 调试级别。 */
#define ZEPL_LOG_LEVEL_DBG            ZEPL_OS_PORT_LOG_LEVEL_DBG

/** 错误日志。 */
#define ZEPL_LOG_ERR(...)             ZEPL_OS_PORT_LOG_ERR(__VA_ARGS__)
/** 警告日志。 */
#define ZEPL_LOG_WRN(...)             ZEPL_OS_PORT_LOG_WRN(__VA_ARGS__)
/** 信息日志。 */
#define ZEPL_LOG_INF(...)             ZEPL_OS_PORT_LOG_INF(__VA_ARGS__)
/** 调试日志。 */
#define ZEPL_LOG_DBG(...)             ZEPL_OS_PORT_LOG_DBG(__VA_ARGS__)

#endif /* ZEPL_OS_LOG_H */
