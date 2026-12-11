/**
 * @file zepl_os_zephyr_common.c
 * @brief Zephyr 上的公共汇合线程
 *
 * 创建始终使用不等待。永久等待的挂起由公共入口包装完成，不使用内核的永久延迟。
 * @author zeh
 * @version 1.1
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.1     zeh    当前线程标识只留在头文件的 inline 里
 * 2026-12-11 1.0     zeh    对照构建的线程包装
 */

#include <zephyr/kernel.h>

#include <zeplod/zepl_os/zepl_os.h>

#include "zepl_os_join.h"
#include "zepl_os_join_state.h"

/**
 * @brief 入口返回后终止当前线程。
 */
static void zepl_os_zephyr_common_delete_self(void) {
    k_thread_abort(k_current_get());
}

/**
 * @brief 三参内核入口。挂起创建时先等启动信号。
 */
static void zepl_os_zephyr_common_trampoline(void* p1, void* p2, void* p3) {
    zepl_os_thread_t* thread = p1;

    (void) p2;
    (void) p3;
    zepl_os_join_body((thread->start_gated != 0u) ? &thread->start_sem : NULL, thread->entry, thread->arg,
                      &thread->exit_sem, zepl_os_zephyr_common_delete_self);
}

/**
 * @brief 退出信号已经给出后，等待内核确认线程结束。
 */
static int zepl_os_zephyr_common_reclaim(void* native) {
    int rc = k_thread_join((k_tid_t) native, K_FOREVER);

    if (rc == -EBUSY) {
        return -EAGAIN;
    }
    return rc;
}

zepl_os_thread_id_t zepl_os_port_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack, size_t stack_size,
                                               zepl_os_thread_entry_t entry, void* arg, int prio,
                                               zepl_os_timeout_t delay) {
    int rc;

    if ((thread == NULL) || (stack == NULL) || (entry == NULL) || (stack_size == 0u)) {
        return NULL;
    }

    thread->entry = entry;
    thread->arg = arg;
    thread->start_gated = ZEPL_OS_TIMEOUT_EQ(delay, ZEPL_OS_FOREVER) ? 1u : 0u;
    thread->tid = &thread->native;

    rc = zepl_os_sem_init(&thread->exit_sem, 0u, 1u);
    if (rc != 0) {
        thread->state = ZEPL_OS_JOIN_NONE;
        return NULL;
    }
    if (thread->start_gated != 0u) {
        rc = zepl_os_sem_init(&thread->start_sem, 0u, 1u);
        if (rc != 0) {
            (void) zepl_os_sem_deinit(&thread->exit_sem);
            thread->state = ZEPL_OS_JOIN_NONE;
            return NULL;
        }
    }

    thread->state = ZEPL_OS_JOIN_LIVE;
    thread->tid = k_thread_create(&thread->native, stack, stack_size, zepl_os_zephyr_common_trampoline, thread, NULL,
                                  NULL, prio, 0u, K_NO_WAIT);
    return thread->tid;
}

int zepl_os_port_thread_start(zepl_os_thread_t* thread) {
    if ((thread == NULL) || (thread->state != ZEPL_OS_JOIN_LIVE)) {
        return -EINVAL;
    }
    if (thread->start_gated != 0u) {
        zepl_os_sem_give(&thread->start_sem);
    }
    return 0;
}

int zepl_os_port_thread_join(zepl_os_thread_t* thread, zepl_os_timeout_t timeout) {
    int rc;

    if (thread == NULL) {
        return -EINVAL;
    }
    if ((thread->state == ZEPL_OS_JOIN_LIVE) && (thread->tid == k_current_get())) {
        return -EDEADLK;
    }
    if (thread->state == ZEPL_OS_JOIN_DONE) {
        return 0;
    }
    if (thread->state != ZEPL_OS_JOIN_LIVE) {
        return -EINVAL;
    }

    rc = zepl_os_join_wait(&thread->exit_sem, timeout, 0, zepl_os_zephyr_common_reclaim, thread->tid);
    if (rc == 0) {
        thread->state = ZEPL_OS_JOIN_DONE;
    }
    return rc;
}

int zepl_os_port_thread_deinit(zepl_os_thread_t* thread) {
    int rc;

    if (thread == NULL) {
        return -EINVAL;
    }
    if (thread->state == ZEPL_OS_JOIN_NONE) {
        return 0;
    }
    if (thread->state == ZEPL_OS_JOIN_LIVE) {
        return -EBUSY;
    }
    if (thread->state != ZEPL_OS_JOIN_DONE) {
        return -EINVAL;
    }

    rc = zepl_os_sem_deinit(&thread->exit_sem);
    if (rc != 0) {
        return rc;
    }
    if (thread->start_gated != 0u) {
        rc = zepl_os_sem_deinit(&thread->start_sem);
        if (rc != 0) {
            return rc;
        }
        thread->start_gated = 0u;
    }
    thread->tid = NULL;
    thread->state = ZEPL_OS_JOIN_NONE;
    return 0;
}

zepl_os_thread_id_t zepl_os_port_thread_get_id(zepl_os_thread_t* thread) {
    if ((thread == NULL) || (thread->state != ZEPL_OS_JOIN_LIVE)) {
        return NULL;
    }
    return thread->tid;
}

int zepl_os_port_thread_set_name(zepl_os_thread_t* thread, const char* name) {
    if ((thread == NULL) || (name == NULL) || (thread->state != ZEPL_OS_JOIN_LIVE)) {
        return -EINVAL;
    }
    return k_thread_name_set(thread->tid, name);
}
