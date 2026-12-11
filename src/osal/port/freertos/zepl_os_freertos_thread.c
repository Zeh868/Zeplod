/**
 * @file zepl_os_freertos_thread.c
 * @brief FreeRTOS 线程创建、启动与汇合
 *
 * 挂起创建在入口里等待信号，不在创建后立刻调用 vTaskSuspend。
 * 静态任务删除后，TCB 要等空闲任务执行 portCLEAN_UP_TCB 才能复用。
 * V11.3.3 tasks.c 里 vTaskDelete 自删只把 TCB 挂到终止链表；
 * prvDeleteTCB 对静态栈和静态 TCB 不释放内存，但会调用 portCLEAN_UP_TCB。
 * POSIX port.c 的 vPortCancelThread 仍通过 pxTopOfStack 读取栈顶的 Thread_t。
 * eDeleted 在 TCB 还挂在终止链表上时就已经成立，不能当作可复用信号。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    线程创建与汇合
 */

#include "zepl_os_join.h"
#include "zepl_os_join_state.h"

#include <stddef.h>
#include <stdio.h>

_Static_assert(offsetof(StaticTask_t, xDummy3) == sizeof(void*), "state list item follows pxTopOfStack");
_Static_assert(configUSE_LIST_DATA_INTEGRITY_CHECK_BYTES == 0, "list item overlay requires integrity bytes off");

/** 确认任务离开调度链表的轮询上限。每轮让出 1 tick。 */
#define ZEPL_OS_FR_RECLAIM_SPINS 50

static uint32_t g_zepl_os_fr_name_seq;

/**
 * @brief 逻辑优先级取反，并限制在空闲任务和定时器任务之间。
 */
static UBaseType_t zepl_os_fr_map_prio(int prio) {
    const int ceiling = (int) configTIMER_TASK_PRIORITY - 1;
    int       mapped = ceiling - prio;

    if (mapped < 1) {
        mapped = 1;
    }
    if (mapped > ceiling) {
        mapped = ceiling;
    }
    return (UBaseType_t) mapped;
}

/**
 * @brief 读状态链表项的 pxContainer。完整性校验字节关闭时，pvDummy3[3] 就是该指针。
 *
 * StaticListItem_t 与 ListItem_t 对齐：xItemValue、pxNext、pxPrevious、pvOwner、pxContainer。
 * 无 MPU、无核亲和时，StaticTask_t.xDummy3[0] 覆盖 xStateListItem。
 */
static void* zepl_os_fr_state_container(TaskHandle_t handle) {
    StaticTask_t* tcb = (StaticTask_t*) handle;

    return tcb->xDummy3[0].pvDummy3[3];
}

/**
 * @brief 当前任务给出退出信号后删除自己，不再返回到调用方栈。
 */
static void zepl_os_fr_delete_self(void) {
    vTaskDelete(NULL);
}

/**
 * @brief 任务入口。永久等待的创建先阻塞在启动信号上。
 */
static void zepl_os_fr_task(void* arg) {
    zepl_os_thread_t* thread = arg;
    zepl_os_sem_t*    gate = NULL;

    if (thread->start_gated != 0u) {
        gate = &thread->start_sem;
    }
    zepl_os_join_body(gate, thread->entry, thread->arg, &thread->exit_sem, zepl_os_fr_delete_self);
}

/**
 * @brief 等到状态链表项脱离所有链表，再多等 1 tick 让空闲任务做完 vPortCancelThread。
 */
static int zepl_os_fr_reclaim(void* native) {
    TaskHandle_t handle = native;
    int          spins;

    if (handle == NULL) {
        return -EINVAL;
    }

    for (spins = 0; spins < ZEPL_OS_FR_RECLAIM_SPINS; spins++) {
        void* container;

        taskENTER_CRITICAL();
        container = zepl_os_fr_state_container(handle);
        taskEXIT_CRITICAL();
        if (container == NULL) {
            vTaskDelay(1);
            return 0;
        }
        vTaskDelay(1);
    }
    return -EAGAIN;
}

/**
 * @brief 生成不会和上一次创建撞名的初始任务名。
 */
static void zepl_os_fr_make_name(char* dst, size_t dst_len) {
    uint32_t seq = __atomic_fetch_add(&g_zepl_os_fr_name_seq, 1u, __ATOMIC_RELAXED);
    int      wrote = snprintf(dst, dst_len, "z%u", seq);

    if ((wrote < 0) || (dst_len == 0u)) {
        if (dst_len > 0u) {
            dst[0] = '\0';
        }
    }
}

zepl_os_thread_id_t zepl_os_port_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack, size_t stack_size,
                                               zepl_os_thread_entry_t entry, void* arg, int prio,
                                               zepl_os_timeout_t delay) {
    uint32_t     words;
    int          rc;
    TaskHandle_t handle;

    if ((thread == NULL) || (stack == NULL) || (entry == NULL) || (stack_size < sizeof(StackType_t))) {
        return NULL;
    }

    words = (uint32_t) (stack_size / sizeof(StackType_t));
    if ((words == 0u) || (words > 0xffffu)) {
        return NULL;
    }

    thread->entry = entry;
    thread->arg = arg;
    thread->start_gated = (delay == ZEPL_OS_FOREVER) ? 1u : 0u;
    thread->handle = NULL;
    zepl_os_fr_make_name(thread->name, sizeof(thread->name));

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

    /* 更高优先级的新任务可能在创建调用返回前跑完，退出信号必须先就绪。 */
    thread->state = ZEPL_OS_JOIN_LIVE;
    handle = xTaskCreateStatic(zepl_os_fr_task, thread->name, (configSTACK_DEPTH_TYPE) words, thread,
                               zepl_os_fr_map_prio(prio), stack, &thread->tcb);
    if (handle == NULL) {
        (void) zepl_os_sem_deinit(&thread->exit_sem);
        if (thread->start_gated != 0u) {
            (void) zepl_os_sem_deinit(&thread->start_sem);
        }
        thread->state = ZEPL_OS_JOIN_NONE;
        return NULL;
    }
    thread->handle = handle;
    return handle;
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
    if ((thread->state == ZEPL_OS_JOIN_LIVE) && (thread->handle == xTaskGetCurrentTaskHandle())) {
        return -EDEADLK;
    }
    if (thread->state == ZEPL_OS_JOIN_DONE) {
        return 0;
    }
    if (thread->state != ZEPL_OS_JOIN_LIVE) {
        return -EINVAL;
    }

    rc = zepl_os_join_wait(&thread->exit_sem, timeout, 0, zepl_os_fr_reclaim, thread->handle);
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
    thread->handle = NULL;
    thread->state = ZEPL_OS_JOIN_NONE;
    return 0;
}

zepl_os_thread_id_t zepl_os_port_thread_get_id(zepl_os_thread_t* thread) {
    if ((thread == NULL) || (thread->state != ZEPL_OS_JOIN_LIVE)) {
        return NULL;
    }
    return thread->handle;
}

zepl_os_thread_id_t zepl_os_port_thread_self(void) {
    return xTaskGetCurrentTaskHandle();
}

int zepl_os_port_thread_set_name(zepl_os_thread_t* thread, const char* name) {
    char* kernel;
    int   wrote;

    if ((thread == NULL) || (name == NULL) || (thread->state != ZEPL_OS_JOIN_LIVE)) {
        return -EINVAL;
    }

    wrote = snprintf(thread->name, sizeof(thread->name), "%s", name);
    if (wrote < 0) {
        return -EIO;
    }
    kernel = pcTaskGetName(thread->handle);
    if (kernel != NULL) {
        wrote = snprintf(kernel, configMAX_TASK_NAME_LEN, "%s", thread->name);
        if (wrote < 0) {
            return -EIO;
        }
    }
    return 0;
}
