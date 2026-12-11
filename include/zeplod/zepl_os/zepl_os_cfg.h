/**
 * @file zepl_os_cfg.h
 * @brief 配置与存储修饰
 *
 * 框架继续使用现有配置宏名。这里只提供能力宏的公共别名，以及对齐、非初始化段修饰。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    配置入口
 */

#ifndef ZEPL_OS_CFG_H
#define ZEPL_OS_CFG_H

#include "zepl_os_types.h"

/** 按字节对齐。 */
#define ZEPL_OS_ALIGNED(n)   ZEPL_OS_PORT_ALIGNED(n)
/** 放入不初始化的保留内存。主机仿真没有该段时由 port 退化为空修饰。 */
#define ZEPL_OS_NOINIT       ZEPL_OS_PORT_NOINIT
/** 判断配置项是否启用。参数是配置宏名。 */
#define ZEPL_IS_ENABLED(cfg) ZEPL_OS_PORT_IS_ENABLED(cfg)

#endif /* ZEPL_OS_CFG_H */
