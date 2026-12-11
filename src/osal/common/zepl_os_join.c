/**
 * @file zepl_os_join.c
 * @brief 汇合包装实现
 *
 * 只使用公共信号量。线程何时真正离开调用方栈，由 port 的回收回调确认。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    汇合包装
 */

#include "zepl_os_join.h"

void zepl_os_join_body(zepl_os_sem_t* start_sem, zepl_os_thread_entry_t entry, void* arg, zepl_os_sem_t* exit_sem,
                       void (*delete_self)(void)) {
    if (start_sem != NULL) {
        (void) zepl_os_sem_take(start_sem, ZEPL_OS_FOREVER);
    }
    if (entry != NULL) {
        entry(arg);
    }
    if (exit_sem != NULL) {
        zepl_os_sem_give(exit_sem);
    }
    if (delete_self != NULL) {
        delete_self();
    }
}

int zepl_os_join_wait(zepl_os_sem_t* exit_sem, zepl_os_timeout_t timeout, int already_done,
                      int (*reclaim)(void* native), void* native) {
    int rc;

    if (already_done != 0) {
        return 0;
    }
    if (exit_sem == NULL) {
        return -EINVAL;
    }
    rc = zepl_os_sem_take(exit_sem, timeout);
    if (rc != 0) {
        return rc;
    }
    if (reclaim != NULL) {
        rc = reclaim(native);
        if (rc != 0) {
            /* 退出信号已经取走。回收未完成时放回，调用方可以再次汇合。 */
            zepl_os_sem_give(exit_sem);
            return rc;
        }
    }
    return 0;
}
