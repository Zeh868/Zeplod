/**
 * @file zepl_os_join_state.h
 * @brief 线程汇合状态字节
 *
 * 全零表示未创建。port 与公共汇合包装共用这组数值，本头不包含平台头。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    汇合状态常量
 */

#ifndef ZEPL_OS_JOIN_STATE_H
#define ZEPL_OS_JOIN_STATE_H

/** 未创建，或已经反初始化。全零控制块处于此状态。 */
#define ZEPL_OS_JOIN_NONE 0u
/** 已创建，调用方尚未完成成功的汇合。 */
#define ZEPL_OS_JOIN_LIVE 1u
/** 汇合已成功，控制块可以再次创建。 */
#define ZEPL_OS_JOIN_DONE 2u

#endif /* ZEPL_OS_JOIN_STATE_H */
