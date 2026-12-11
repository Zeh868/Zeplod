/**
 * @file zepl_os_zephyr.h
 * @brief Zephyr port：类型别名与 inline 直通
 *
 * 本文件不在中立集内，可以引用平台头。公共头只调用这里的 `zepl_os_port_*`，
 * 不出现平台符号。线程入口跳板在 `zepl_os_zephyr_thread.c`，避免把函数指针
 * 强转成三参入口。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    Zephyr 类型别名、直通与能力宏
 */

#ifndef ZEPL_OS_ZEPHYR_H
#define ZEPL_OS_ZEPHYR_H

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct k_thread         zepl_os_thread_t;
typedef k_tid_t                 zepl_os_thread_id_t;
typedef k_thread_stack_t        zepl_os_stack_t;
typedef struct k_mutex          zepl_os_mutex_t;
typedef struct k_sem            zepl_os_sem_t;
typedef struct k_spinlock       zepl_os_spinlock_t;
typedef k_spinlock_key_t        zepl_os_spinlock_key_t;
typedef unsigned int            zepl_os_irq_key_t;
typedef struct k_msgq           zepl_os_msgq_t;
typedef struct k_mem_slab       zepl_os_slab_t;
typedef struct k_timer          zepl_os_timer_t;
typedef k_timeout_t             zepl_os_timeout_t;
typedef k_timepoint_t           zepl_os_deadline_t;
typedef atomic_t                zepl_os_atomic_t;
typedef atomic_val_t            zepl_os_atomic_val_t;
typedef struct k_work           zepl_os_work_t;
typedef struct k_work_delayable zepl_os_dwork_t;
typedef struct k_work_q         zepl_os_workq_t;

typedef void (*zepl_os_thread_entry_t)(void* arg);
typedef void (*zepl_os_timer_expiry_fn)(zepl_os_timer_t* timer);
typedef void (*zepl_os_timer_stop_fn)(zepl_os_timer_t* timer);
typedef void (*zepl_os_dwork_fn_t)(zepl_os_work_t* work);

typedef struct zepl_os_msgq_attrs {
    size_t   msg_size;
    uint32_t max_msgs;
    uint32_t used_msgs;
} zepl_os_msgq_attrs_t;

#define ZEPL_OS_TIMER_RUNS_IN_ISR 1
#define ZEPL_OS_HAS_CYCLE64       1
#define ZEPL_OS_HAS_BUSY_WAIT     1

#ifdef CONFIG_ZEPL_OS_HAS_DWORK
#define ZEPL_OS_HAS_DWORK 1
#else
#define ZEPL_OS_HAS_DWORK 0
#endif

#ifdef CONFIG_ZEPL_OS_HAS_THREAD_NAME
#define ZEPL_OS_HAS_THREAD_NAME 1
#else
#define ZEPL_OS_HAS_THREAD_NAME 0
#endif

#define ZEPL_OS_PORT_NO_WAIT                               K_NO_WAIT
#define ZEPL_OS_PORT_FOREVER                               K_FOREVER
#define ZEPL_OS_PORT_MS(ms)                                K_MSEC(ms)
#define ZEPL_OS_PORT_SEC(sec)                              K_SECONDS(sec)
#define ZEPL_OS_PORT_TIMEOUT_EQ(a, b)                      K_TIMEOUT_EQ((a), (b))

#define ZEPL_OS_PORT_STACK_DEFINE(name, size)              K_THREAD_STACK_DEFINE(name, size)
#define ZEPL_OS_PORT_STACK_ARRAY_DEFINE(name, count, size) K_THREAD_STACK_ARRAY_DEFINE(name, count, size)
#define ZEPL_OS_PORT_STACK_SIZEOF(name)                    K_THREAD_STACK_SIZEOF(name)
#define ZEPL_OS_PORT_KSTACK_MEMBER(name, size)             K_KERNEL_STACK_MEMBER(name, size)
#define ZEPL_OS_PORT_KSTACK_SIZEOF(name)                   K_KERNEL_STACK_SIZEOF(name)

#define ZEPL_OS_PORT_MUTEX_DEFINE(name)                    K_MUTEX_DEFINE(name)
#define ZEPL_OS_PORT_SEM_DEFINE(name, initial, limit)      K_SEM_DEFINE(name, initial, limit)
#define ZEPL_OS_PORT_SEM_MAX_LIMIT                         K_SEM_MAX_LIMIT

#define ZEPL_OS_MSGQ_MAX_MSG_SIZE                          65535
#define ZEPL_OS_PORT_MSGQ_STORAGE_SIZE(msg_size, count)                                                                \
    (sizeof(char[((msg_size) <= ZEPL_OS_MSGQ_MAX_MSG_SIZE) ? 1 : -1]) * 0u + (size_t) (msg_size) * (size_t) (count))

#define ZEPL_OS_PORT_SLAB_DEFINE(name, block_size, count, align) K_MEM_SLAB_DEFINE(name, block_size, count, align)

#define ZEPL_OS_PORT_INIT_DEFINE(fn, prio)                       SYS_INIT(fn, POST_KERNEL, prio)
#define ZEPL_OS_PORT_ALIGNED(n)                                  __aligned(n)
#define ZEPL_OS_PORT_NOINIT                                      __noinit
#define ZEPL_OS_PORT_IS_ENABLED(cfg)                             IS_ENABLED(cfg)
#define ZEPL_OS_PORT_BUILD_ASSERT(cond, msg)                     BUILD_ASSERT(cond, msg)
#define ZEPL_OS_PORT_ASSERT(cond, msg)                           __ASSERT(cond, msg)
#define ZEPL_OS_PORT_ASSERT_NO_MSG(cond)                         __ASSERT_NO_MSG(cond)

#define ZEPL_OS_PORT_LOG_MODULE_REGISTER(...)                    LOG_MODULE_REGISTER(__VA_ARGS__)
#define ZEPL_OS_PORT_LOG_MODULE_DECLARE(...)                     LOG_MODULE_DECLARE(__VA_ARGS__)
#define ZEPL_OS_PORT_LOG_LEVEL_ERR                               LOG_LEVEL_ERR
#define ZEPL_OS_PORT_LOG_LEVEL_WRN                               LOG_LEVEL_WRN
#define ZEPL_OS_PORT_LOG_LEVEL_INF                               LOG_LEVEL_INF
#define ZEPL_OS_PORT_LOG_LEVEL_DBG                               LOG_LEVEL_DBG
#define ZEPL_OS_PORT_LOG_ERR(...)                                LOG_ERR(__VA_ARGS__)
#define ZEPL_OS_PORT_LOG_WRN(...)                                LOG_WRN(__VA_ARGS__)
#define ZEPL_OS_PORT_LOG_INF(...)                                LOG_INF(__VA_ARGS__)
#define ZEPL_OS_PORT_LOG_DBG(...)                                LOG_DBG(__VA_ARGS__)

#define ZEPL_OS_PORT_ARG_UNUSED(x)                               ARG_UNUSED(x)
#define ZEPL_OS_PORT_ARRAY_SIZE(a)                               ARRAY_SIZE(a)
#define ZEPL_OS_PORT_CONTAINER_OF(ptr, type, field)              CONTAINER_OF(ptr, type, field)
#define ZEPL_OS_PORT_MIN(a, b)                                   MIN(a, b)
#define ZEPL_OS_PORT_MAX(a, b)                                   MAX(a, b)
#define ZEPL_OS_PORT_BIT(n)                                      BIT(n)
#define ZEPL_OS_PORT_ATOMIC_INIT(v)                              ATOMIC_INIT(v)

/**
 * @brief 创建线程并返回标识。桥接槽耗尽时返回 NULL。
 */
zepl_os_thread_id_t zepl_os_zephyr_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack, size_t stack_size,
                                                 zepl_os_thread_entry_t entry, void* arg, int prio,
                                                 zepl_os_timeout_t delay);

/**
 * @brief 释放尚未进入入口的桥接槽。没有登记时直接返回 0。
 */
int zepl_os_zephyr_thread_deinit(zepl_os_thread_t* thread);

/** 单参数入口与三参内核入口之间的唯一跳板。 */
void zepl_os_thread_trampoline(void* bridge, void* unused_a, void* unused_b);

static inline zepl_os_thread_id_t zepl_os_port_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack,
                                                             size_t stack_size, zepl_os_thread_entry_t entry, void* arg,
                                                             int prio, zepl_os_timeout_t delay) {
    return zepl_os_zephyr_thread_create(thread, stack, stack_size, entry, arg, prio, delay);
}

static inline int zepl_os_port_thread_start(zepl_os_thread_t* thread) {
    k_thread_start(thread);
    return 0;
}

static inline int zepl_os_port_thread_join(zepl_os_thread_t* thread, zepl_os_timeout_t timeout) {
    int rc;

    /* 汇合自己优先于不等待时的忙返回，契约要求死锁错误。 */
    if (thread == k_current_get()) {
        return -EDEADLK;
    }
    rc = k_thread_join(thread, timeout);
    if (rc == -EBUSY) {
        return -EAGAIN;
    }
    return rc;
}

static inline int zepl_os_port_thread_deinit(zepl_os_thread_t* thread) {
    return zepl_os_zephyr_thread_deinit(thread);
}

static inline zepl_os_thread_id_t zepl_os_port_thread_get_id(zepl_os_thread_t* thread) {
    return (zepl_os_thread_id_t) thread;
}

static inline zepl_os_thread_id_t zepl_os_port_thread_self(void) {
    return k_current_get();
}

static inline int zepl_os_port_thread_set_name(zepl_os_thread_t* thread, const char* name) {
    return k_thread_name_set(thread, name);
}

static inline void zepl_os_port_thread_yield(void) {
    k_yield();
}

static inline void zepl_os_port_thread_sleep(zepl_os_timeout_t timeout) {
    (void) k_sleep(timeout);
}

static inline int zepl_os_port_mutex_init(zepl_os_mutex_t* mutex) {
    k_mutex_init(mutex);
    return 0;
}

static inline int zepl_os_port_mutex_deinit(zepl_os_mutex_t* mutex) {
    (void) mutex;
    return 0;
}

static inline int zepl_os_port_mutex_lock(zepl_os_mutex_t* mutex, zepl_os_timeout_t timeout) {
    int rc = k_mutex_lock(mutex, timeout);

    /* 不等待且未获得时平台返回忙，契约统一为暂时不可得。 */
    if (rc == -EBUSY) {
        return -EAGAIN;
    }
    return rc;
}

static inline int zepl_os_port_mutex_unlock(zepl_os_mutex_t* mutex) {
    return k_mutex_unlock(mutex);
}

static inline int zepl_os_port_sem_init(zepl_os_sem_t* sem, unsigned int initial, unsigned int limit) {
    return k_sem_init(sem, initial, limit);
}

static inline int zepl_os_port_sem_deinit(zepl_os_sem_t* sem) {
    (void) sem;
    return 0;
}

static inline void zepl_os_port_sem_give(zepl_os_sem_t* sem) {
    k_sem_give(sem);
}

static inline void zepl_os_port_sem_give_from_isr(zepl_os_sem_t* sem) {
    k_sem_give(sem);
}

static inline int zepl_os_port_sem_take(zepl_os_sem_t* sem, zepl_os_timeout_t timeout) {
    int rc = k_sem_take(sem, timeout);

    /* 不等待且计数为 0 时平台返回忙，契约统一为暂时不可得。 */
    if (rc == -EBUSY) {
        return -EAGAIN;
    }
    return rc;
}

static inline void zepl_os_port_sem_reset(zepl_os_sem_t* sem) {
    k_sem_reset(sem);
}

static inline zepl_os_spinlock_key_t zepl_os_port_spin_lock(zepl_os_spinlock_t* lock) {
    return k_spin_lock(lock);
}

static inline void zepl_os_port_spin_unlock(zepl_os_spinlock_t* lock, zepl_os_spinlock_key_t key) {
    k_spin_unlock(lock, key);
}

static inline zepl_os_irq_key_t zepl_os_port_irq_lock(void) {
    return irq_lock();
}

static inline void zepl_os_port_irq_unlock(zepl_os_irq_key_t key) {
    irq_unlock(key);
}

static inline int zepl_os_port_msgq_init(zepl_os_msgq_t* queue, char* storage, size_t storage_size, size_t msg_size,
                                         uint32_t max_msgs) {
    if ((queue == NULL) || (storage == NULL) || (msg_size == 0u) || (max_msgs == 0u) ||
        (msg_size > ZEPL_OS_MSGQ_MAX_MSG_SIZE) || (storage_size < (msg_size * (size_t) max_msgs))) {
        return -EINVAL;
    }
    k_msgq_init(queue, storage, msg_size, max_msgs);
    return 0;
}

static inline int zepl_os_port_msgq_deinit(zepl_os_msgq_t* queue) {
    (void) queue;
    return 0;
}

static inline int zepl_os_port_msgq_put(zepl_os_msgq_t* queue, const void* data, zepl_os_timeout_t timeout) {
    return k_msgq_put(queue, data, timeout);
}

static inline int zepl_os_port_msgq_put_from_isr(zepl_os_msgq_t* queue, const void* data) {
    return k_msgq_put(queue, data, K_NO_WAIT);
}

static inline int zepl_os_port_msgq_get(zepl_os_msgq_t* queue, void* data, zepl_os_timeout_t timeout) {
    return k_msgq_get(queue, data, timeout);
}

static inline int zepl_os_port_msgq_purge(zepl_os_msgq_t* queue) {
    k_msgq_purge(queue);
    return 0;
}

static inline uint32_t zepl_os_port_msgq_num_used_get(zepl_os_msgq_t* queue) {
    return k_msgq_num_used_get(queue);
}

static inline int zepl_os_port_msgq_get_attrs(zepl_os_msgq_t* queue, zepl_os_msgq_attrs_t* attrs) {
    struct k_msgq_attrs native;

    if (attrs == NULL) {
        return -EINVAL;
    }
    k_msgq_get_attrs(queue, &native);
    attrs->msg_size = native.msg_size;
    attrs->max_msgs = native.max_msgs;
    attrs->used_msgs = native.used_msgs;
    return 0;
}

static inline int zepl_os_port_msgq_wait_data(zepl_os_msgq_t* queue, zepl_os_timeout_t timeout) {
    struct k_poll_event event =
        K_POLL_EVENT_INITIALIZER(K_POLL_TYPE_MSGQ_DATA_AVAILABLE, K_POLL_MODE_NOTIFY_ONLY, queue);

    return k_poll(&event, 1, timeout);
}

static inline int zepl_os_port_slab_alloc(zepl_os_slab_t* slab, void** block, zepl_os_timeout_t timeout) {
    if ((block == NULL) || (k_is_in_isr() && !K_TIMEOUT_EQ(timeout, K_NO_WAIT))) {
        return -EINVAL;
    }
    return k_mem_slab_alloc(slab, block, timeout);
}

static inline void zepl_os_port_slab_free(zepl_os_slab_t* slab, void* block) {
    k_mem_slab_free(slab, block);
}

static inline uint32_t zepl_os_port_slab_num_used_get(zepl_os_slab_t* slab) {
    return k_mem_slab_num_used_get(slab);
}

static inline uint32_t zepl_os_port_slab_num_free_get(zepl_os_slab_t* slab) {
    return k_mem_slab_num_free_get(slab);
}

static inline void* zepl_os_port_heap_alloc(size_t size) {
    return k_malloc(size);
}

static inline void zepl_os_port_heap_free(void* ptr) {
    k_free(ptr);
}

static inline int zepl_os_port_timer_init(zepl_os_timer_t* timer, zepl_os_timer_expiry_fn expiry,
                                          zepl_os_timer_stop_fn stop) {
    k_timer_init(timer, expiry, stop);
    return 0;
}

static inline int zepl_os_port_timer_deinit(zepl_os_timer_t* timer) {
    (void) timer;
    return 0;
}

static inline int zepl_os_port_timer_start(zepl_os_timer_t* timer, zepl_os_timeout_t duration,
                                           zepl_os_timeout_t period) {
    k_timer_start(timer, duration, period);
    return 0;
}

static inline int zepl_os_port_timer_stop(zepl_os_timer_t* timer) {
    k_timer_stop(timer);
    return 0;
}

static inline int64_t zepl_os_port_uptime_get(void) {
    return k_uptime_get();
}

static inline uint32_t zepl_os_port_uptime_get_32(void) {
    return k_uptime_get_32();
}

static inline zepl_os_deadline_t zepl_os_port_deadline_calc(zepl_os_timeout_t timeout) {
    return sys_timepoint_calc(timeout);
}

static inline zepl_os_timeout_t zepl_os_port_deadline_timeout(zepl_os_deadline_t deadline) {
    return sys_timepoint_timeout(deadline);
}

static inline bool zepl_os_port_deadline_expired(zepl_os_deadline_t deadline) {
    return sys_timepoint_expired(deadline);
}

static inline uint64_t zepl_os_port_cycle_get_64(void) {
    return k_cycle_get_64();
}

static inline uint32_t zepl_os_port_hw_cycles_per_sec(void) {
    return sys_clock_hw_cycles_per_sec();
}

static inline void zepl_os_port_busy_wait(uint32_t usec) {
    k_busy_wait(usec);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_get(const zepl_os_atomic_t* target) {
    return atomic_get(target);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_set(zepl_os_atomic_t* target, zepl_os_atomic_val_t value) {
    return atomic_set(target, value);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_inc(zepl_os_atomic_t* target) {
    return atomic_inc(target);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_dec(zepl_os_atomic_t* target) {
    return atomic_dec(target);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_add(zepl_os_atomic_t* target, zepl_os_atomic_val_t value) {
    return atomic_add(target, value);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_clear(zepl_os_atomic_t* target) {
    return atomic_clear(target);
}

static inline bool zepl_os_port_atomic_cas(zepl_os_atomic_t* target, zepl_os_atomic_val_t old_val,
                                           zepl_os_atomic_val_t new_val) {
    return atomic_cas(target, old_val, new_val);
}

static inline bool zepl_os_port_atomic_test_and_set_bit(zepl_os_atomic_t* target, int bit) {
    return atomic_test_and_set_bit(target, bit);
}

static inline void zepl_os_port_atomic_clear_bit(zepl_os_atomic_t* target, int bit) {
    atomic_clear_bit(target, bit);
}

static inline bool zepl_os_port_is_in_isr(void) {
    return k_is_in_isr();
}

static inline uint16_t zepl_os_port_get_le16(const uint8_t* src) {
    return sys_get_le16(src);
}

static inline uint32_t zepl_os_port_get_le32(const uint8_t* src) {
    return sys_get_le32(src);
}

static inline void zepl_os_port_put_le16(uint8_t* dst, uint16_t value) {
    sys_put_le16(value, dst);
}

static inline void zepl_os_port_put_le32(uint8_t* dst, uint32_t value) {
    sys_put_le32(value, dst);
}

static inline int zepl_os_port_workq_start(zepl_os_workq_t* queue, zepl_os_stack_t* stack, size_t stack_size, int prio,
                                           const char* name) {
    const struct k_work_queue_config config = {
        .name = name,
    };

    k_work_queue_start(queue, stack, stack_size, prio, (name != NULL) ? &config : NULL);
    return 0;
}

static inline int zepl_os_port_dwork_init(zepl_os_dwork_t* dwork, zepl_os_dwork_fn_t handler) {
    k_work_init_delayable(dwork, handler);
    return 0;
}

static inline int zepl_os_port_dwork_schedule(zepl_os_dwork_t* dwork, zepl_os_timeout_t delay) {
    return k_work_schedule(dwork, delay);
}

static inline int zepl_os_port_dwork_reschedule(zepl_os_workq_t* queue, zepl_os_dwork_t* dwork,
                                                zepl_os_timeout_t delay) {
    return k_work_reschedule_for_queue(queue, dwork, delay);
}

static inline int zepl_os_port_dwork_cancel_sync(zepl_os_dwork_t* dwork) {
    struct k_work_sync sync;

    (void) k_work_cancel_delayable_sync(dwork, &sync);
    return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* ZEPL_OS_ZEPHYR_H */
