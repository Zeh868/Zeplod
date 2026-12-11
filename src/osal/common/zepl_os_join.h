/**
 * @file zepl_os_join.h
 * @brief 无原生汇合时的入口包装与等待
 *
 * 入口先可选地等待启动信号，再调用用户函数，然后给出退出信号。
 * 删除自身的动作由 port 传入，给出退出信号之后才调用。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    汇合包装
 */

#ifndef ZEPL_OS_JOIN_H
#define ZEPL_OS_JOIN_H

#include <zeplod/zepl_os/zepl_os.h>

/**
 * @brief 线程入口包装
 *
 * `start_sem` 非 NULL 时先永久等待它，用户函数因此不会在启动之前运行。
 * 用户函数返回后给出退出信号，再调用 `delete_self`。port 应让该回调不再返回。
 *
 * @param start_sem 启动信号量；不需要挂起创建时为 NULL
 * @param entry 用户入口，不可为 NULL
 * @param arg 传给入口的指针，可为 NULL
 * @param exit_sem 退出信号量，不可为 NULL
 * @param delete_self 结束当前线程的回调，可为 NULL
 */
void zepl_os_join_body(zepl_os_sem_t* start_sem, zepl_os_thread_entry_t entry, void* arg, zepl_os_sem_t* exit_sem,
                       void (*delete_self)(void));

/**
 * @brief 等待线程给出退出信号，再等待 port 确认资源可复用
 *
 * @param exit_sem 退出信号量，不可为 NULL
 * @param timeout 等待上限
 * @param already_done 非 0 表示已经成功汇合过
 * @param reclaim 拿到退出信号后的回收确认，可为 NULL
 * @param native 传给 `reclaim` 的内核对象
 * @return 已经退出；超时或暂时不可得
 */
int zepl_os_join_wait(zepl_os_sem_t* exit_sem, zepl_os_timeout_t timeout, int already_done,
                      int (*reclaim)(void* native), void* native);

#endif /* ZEPL_OS_JOIN_H */
