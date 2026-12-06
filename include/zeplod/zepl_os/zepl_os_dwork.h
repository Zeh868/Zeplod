/**
 * @file zepl_os_dwork.h
 * @brief 可选的延迟工作
 *
 * 只有 `ZEPL_OS_HAS_DWORK` 为 1 的 port 提供这些函数。处理函数收到的是工作对象指针。
 * 同步取消不得在该工作队列所属线程里调用。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    延迟工作接口
 */

#ifndef ZEPL_OS_DWORK_H
#define ZEPL_OS_DWORK_H

#include "zepl_os_types.h"

/**
 * @brief 启动私有工作队列线程
 *
 * @param queue 队列，不可为 NULL
 * @param stack 栈，不可为 NULL
 * @param stack_size 栈字节数
 * @param prio 逻辑优先级，数值小者优先
 * @param name 线程名，可为 NULL
 * @return 成功
 */
static inline int zepl_os_workq_start(zepl_os_workq_t* queue, zepl_os_stack_t* stack, size_t stack_size, int prio,
                                      const char* name) {
    return zepl_os_port_workq_start(queue, stack, stack_size, prio, name);
}

/**
 * @brief 初始化延迟工作
 *
 * @param dwork 工作对象，不可为 NULL
 * @param handler 处理函数，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_dwork_init(zepl_os_dwork_t* dwork, zepl_os_dwork_fn_t handler) {
    return zepl_os_port_dwork_init(dwork, handler);
}

/**
 * @brief 提交到系统工作队列，延迟后执行
 *
 * @param dwork 工作对象，不可为 NULL
 * @param delay 延迟
 * @return 平台提交结果，0 表示新提交
 */
static inline int zepl_os_dwork_schedule(zepl_os_dwork_t* dwork, zepl_os_timeout_t delay) {
    return zepl_os_port_dwork_schedule(dwork, delay);
}

/**
 * @brief 提交到私有工作队列
 *
 * 对同一项重复调度只保留最后一次。
 *
 * @param queue 私有队列，不可为 NULL
 * @param dwork 工作对象，不可为 NULL
 * @param delay 延迟
 * @return 平台提交结果
 */
static inline int zepl_os_dwork_reschedule(zepl_os_workq_t* queue, zepl_os_dwork_t* dwork, zepl_os_timeout_t delay) {
    return zepl_os_port_dwork_reschedule(queue, dwork, delay);
}

/**
 * @brief 取消延迟工作并等待正在执行的处理函数结束
 *
 * @param dwork 工作对象，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_dwork_cancel_sync(zepl_os_dwork_t* dwork) {
    return zepl_os_port_dwork_cancel_sync(dwork);
}

#endif /* ZEPL_OS_DWORK_H */
