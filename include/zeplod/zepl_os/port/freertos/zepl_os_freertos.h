/**
 * @file zepl_os_freertos.h
 * @brief FreeRTOS port：类型、能力宏与薄封装
 *
 * 逻辑优先级数值小者优先，这里映射到 FreeRTOS 时取反，并避开空闲任务与定时器守护任务。
 * POSIX 移植没有硬中断，定时器回调运行在定时器任务里，因此 `zepl_os_is_in_isr()` 恒为假。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    FreeRTOS 类型、直通与能力宏
 */

#ifndef ZEPL_OS_FREERTOS_H
#define ZEPL_OS_FREERTOS_H

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include "timers.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../../../../../src/osal/common/zepl_os_init.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZEPL_OS_TIMER_RUNS_IN_ISR 0
#define ZEPL_OS_HAS_CYCLE64       1
#define ZEPL_OS_HAS_BUSY_WAIT     1
#define ZEPL_OS_HAS_DWORK         0
#define ZEPL_OS_HAS_THREAD_NAME   1

typedef struct zepl_os_thread zepl_os_thread_t;
typedef TaskHandle_t          zepl_os_thread_id_t;
typedef StackType_t           zepl_os_stack_t;

typedef struct zepl_os_mutex {
    uint8_t           state;
    SemaphoreHandle_t handle;
    StaticSemaphore_t buffer;
} zepl_os_mutex_t;

typedef struct zepl_os_sem {
    uint8_t           state;
    unsigned int      limit;
    SemaphoreHandle_t handle;
    StaticSemaphore_t buffer;
} zepl_os_sem_t;

typedef struct zepl_os_spinlock {
    uint32_t reserved;
} zepl_os_spinlock_t;

typedef uint32_t zepl_os_spinlock_key_t;
typedef uint32_t zepl_os_irq_key_t;

typedef struct zepl_os_msgq {
    uint8_t       state;
    size_t        msg_size;
    uint32_t      max_msgs;
    QueueHandle_t handle;
    StaticQueue_t buffer;
} zepl_os_msgq_t;

typedef TickType_t zepl_os_timeout_t;

typedef struct zepl_os_deadline {
    uint8_t    kind;
    TickType_t tick;
} zepl_os_deadline_t;

typedef int32_t zepl_os_atomic_t;
typedef int32_t zepl_os_atomic_val_t;

typedef struct zepl_os_timer zepl_os_timer_t;
typedef void (*zepl_os_thread_entry_t)(void* arg);
typedef void (*zepl_os_timer_expiry_fn)(zepl_os_timer_t* timer);
typedef void (*zepl_os_timer_stop_fn)(zepl_os_timer_t* timer);

typedef struct zepl_os_work {
    uint8_t dummy;
} zepl_os_work_t;

typedef void (*zepl_os_dwork_fn_t)(zepl_os_work_t* work);

typedef struct zepl_os_dwork {
    uint8_t dummy;
} zepl_os_dwork_t;

typedef struct zepl_os_workq {
    uint8_t dummy;
} zepl_os_workq_t;

struct zepl_os_thread {
    uint8_t                state;
    uint8_t                start_gated;
    TaskHandle_t           handle;
    StaticTask_t           tcb;
    zepl_os_sem_t          exit_sem;
    zepl_os_sem_t          start_sem;
    zepl_os_thread_entry_t entry;
    void*                  arg;
    char                   name[configMAX_TASK_NAME_LEN];
};

struct zepl_os_timer {
    uint8_t                 state;
    uint8_t                 reload;
    TimerHandle_t           handle;
    StaticTimer_t           buffer;
    zepl_os_timer_expiry_fn expiry;
    zepl_os_timer_stop_fn   stop;
};

typedef struct zepl_os_msgq_attrs {
    size_t   msg_size;
    uint32_t max_msgs;
    uint32_t used_msgs;
} zepl_os_msgq_attrs_t;

#include "../../../../../src/osal/common/zepl_os_slab.h"

/** 绝对截止时刻。 */
#define ZEPL_OS_FR_DEADLINE_ABS     0u
/** 永不到期。 */
#define ZEPL_OS_FR_DEADLINE_FOREVER 1u
/** 已经到期。 */
#define ZEPL_OS_FR_DEADLINE_EXPIRED 2u

/**
 * @brief 毫秒向上取整为 tick。0 仍是不等待，正数至少 1，且不等于永久等待。
 */
static inline zepl_os_timeout_t zepl_os_fr_ms_to_ticks(uint64_t ms) {
    uint64_t raw;

    if (ms == 0ull) {
        return 0;
    }
    raw = (ms * (uint64_t) configTICK_RATE_HZ + 999ull) / 1000ull;
    if (raw == 0ull) {
        raw = 1ull;
    }
    if (raw >= (uint64_t) portMAX_DELAY) {
        raw = (uint64_t) portMAX_DELAY - 1ull;
    }
    return (zepl_os_timeout_t) raw;
}

#define ZEPL_OS_PORT_NO_WAIT          ((zepl_os_timeout_t) 0)
#define ZEPL_OS_PORT_FOREVER          (portMAX_DELAY)
#define ZEPL_OS_PORT_MS(ms)           zepl_os_fr_ms_to_ticks((uint64_t) (ms))
#define ZEPL_OS_PORT_SEC(sec)         zepl_os_fr_ms_to_ticks((uint64_t) (sec) * 1000ull)
#define ZEPL_OS_PORT_TIMEOUT_EQ(a, b) ((a) == (b))

#define ZEPL_OS_FR_STACK_WORDS(size)  (((size_t) (size) + sizeof(StackType_t) - 1u) / sizeof(StackType_t))
#define ZEPL_OS_PORT_STACK_DEFINE(name, size)                                                                          \
    StackType_t name[ZEPL_OS_FR_STACK_WORDS(size)] __attribute__((aligned(portBYTE_ALIGNMENT)))
#define ZEPL_OS_PORT_STACK_ARRAY_DEFINE(name, count, size)                                                             \
    StackType_t name[(count)][ZEPL_OS_FR_STACK_WORDS(size)] __attribute__((aligned(portBYTE_ALIGNMENT)))
#define ZEPL_OS_PORT_STACK_SIZEOF(name)               (sizeof(name))
#define ZEPL_OS_PORT_KSTACK_MEMBER(name, size)        StackType_t name[ZEPL_OS_FR_STACK_WORDS(size)]
#define ZEPL_OS_PORT_KSTACK_SIZEOF(name)              (sizeof(name))

#define ZEPL_OS_PORT_MUTEX_DEFINE(name)               zepl_os_mutex_t name
#define ZEPL_OS_PORT_SEM_DEFINE(name, initial, limit) zepl_os_sem_t name
#define ZEPL_OS_PORT_SEM_MAX_LIMIT                    UINT32_MAX

#define ZEPL_OS_MSGQ_MAX_MSG_SIZE                     65535
#define ZEPL_OS_PORT_MSGQ_STORAGE_SIZE(msg_size, count)                                                                \
    (sizeof(char[((msg_size) <= ZEPL_OS_MSGQ_MAX_MSG_SIZE) ? 1 : -1]) * 0u + (size_t) (msg_size) * (size_t) (count))

#define ZEPL_OS_PORT_SLAB_DEFINE(name, block_size, count, align) ZEPL_OS_SLAB_INSTANCE(name, block_size, count, align)

#define ZEPL_OS_PORT_INIT_DEFINE(fn, prio)                                                                             \
    static void zepl_os_init_reg_##fn(void) __attribute__((constructor));                                              \
    static void zepl_os_init_reg_##fn(void) {                                                                          \
        zepl_os_init_register((fn), (prio));                                                                           \
    }

#define ZEPL_OS_PORT_ALIGNED(n) __attribute__((aligned(n)))
#define ZEPL_OS_PORT_NOINIT
#define ZEPL_OS_PORT_IS_ENABLED(cfg)         0
#define ZEPL_OS_PORT_BUILD_ASSERT(cond, msg) _Static_assert((cond), msg)
#define ZEPL_OS_PORT_ASSERT(cond, msg)                                                                                 \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "assert %s:%d %s\n", __FILE__, __LINE__, (const char*) (msg));                             \
            abort();                                                                                                   \
        }                                                                                                              \
    } while (0)
#define ZEPL_OS_PORT_ASSERT_NO_MSG(cond)                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "assert %s:%d\n", __FILE__, __LINE__);                                                     \
            abort();                                                                                                   \
        }                                                                                                              \
    } while (0)

#define ZEPL_OS_PORT_LOG_MODULE_REGISTER(...)
#define ZEPL_OS_PORT_LOG_MODULE_DECLARE(...)
#define ZEPL_OS_PORT_LOG_LEVEL_ERR 1
#define ZEPL_OS_PORT_LOG_LEVEL_WRN 2
#define ZEPL_OS_PORT_LOG_LEVEL_INF 3
#define ZEPL_OS_PORT_LOG_LEVEL_DBG 4
#define ZEPL_OS_PORT_LOG_ERR(...)                                                                                      \
    do {                                                                                                               \
    } while (0)
#define ZEPL_OS_PORT_LOG_WRN(...)                                                                                      \
    do {                                                                                                               \
    } while (0)
#define ZEPL_OS_PORT_LOG_INF(...)                                                                                      \
    do {                                                                                                               \
    } while (0)
#define ZEPL_OS_PORT_LOG_DBG(...)                                                                                      \
    do {                                                                                                               \
    } while (0)

#define ZEPL_OS_PORT_ARG_UNUSED(x)                  ((void) (x))
#define ZEPL_OS_PORT_ARRAY_SIZE(a)                  (sizeof(a) / sizeof((a)[0]))
#define ZEPL_OS_PORT_CONTAINER_OF(ptr, type, field) ((type*) ((char*) (ptr) - offsetof(type, field)))
#define ZEPL_OS_PORT_MIN(a, b)                      (((a) < (b)) ? (a) : (b))
#define ZEPL_OS_PORT_MAX(a, b)                      (((a) > (b)) ? (a) : (b))
#define ZEPL_OS_PORT_BIT(n)                         (1UL << (n))
#define ZEPL_OS_PORT_ATOMIC_INIT(v)                 (v)

/**
 * @brief 创建线程。`delay` 为永久等待时，入口在 `start` 之前不会运行。
 */
zepl_os_thread_id_t zepl_os_port_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack, size_t stack_size,
                                               zepl_os_thread_entry_t entry, void* arg, int prio,
                                               zepl_os_timeout_t delay);
int                 zepl_os_port_thread_start(zepl_os_thread_t* thread);
int                 zepl_os_port_thread_join(zepl_os_thread_t* thread, zepl_os_timeout_t timeout);
int                 zepl_os_port_thread_deinit(zepl_os_thread_t* thread);
zepl_os_thread_id_t zepl_os_port_thread_get_id(zepl_os_thread_t* thread);
zepl_os_thread_id_t zepl_os_port_thread_self(void);
int                 zepl_os_port_thread_set_name(zepl_os_thread_t* thread, const char* name);

static inline void zepl_os_port_thread_yield(void) {
    taskYIELD();
}

static inline void zepl_os_port_thread_sleep(zepl_os_timeout_t timeout) {
    vTaskDelay(timeout);
}

int  zepl_os_port_mutex_init(zepl_os_mutex_t* mutex);
int  zepl_os_port_mutex_deinit(zepl_os_mutex_t* mutex);
int  zepl_os_port_mutex_lock(zepl_os_mutex_t* mutex, zepl_os_timeout_t timeout);
int  zepl_os_port_mutex_unlock(zepl_os_mutex_t* mutex);
int  zepl_os_port_sem_init(zepl_os_sem_t* sem, unsigned int initial, unsigned int limit);
int  zepl_os_port_sem_deinit(zepl_os_sem_t* sem);
void zepl_os_port_sem_give(zepl_os_sem_t* sem);
void zepl_os_port_sem_give_from_isr(zepl_os_sem_t* sem);
int  zepl_os_port_sem_take(zepl_os_sem_t* sem, zepl_os_timeout_t timeout);
void zepl_os_port_sem_reset(zepl_os_sem_t* sem);

static inline zepl_os_spinlock_key_t zepl_os_port_spin_lock(zepl_os_spinlock_t* lock) {
    (void) lock;
    taskENTER_CRITICAL();
    return 0u;
}

static inline void zepl_os_port_spin_unlock(zepl_os_spinlock_t* lock, zepl_os_spinlock_key_t key) {
    (void) lock;
    (void) key;
    taskEXIT_CRITICAL();
}

static inline zepl_os_irq_key_t zepl_os_port_irq_lock(void) {
    taskENTER_CRITICAL();
    return 0u;
}

static inline void zepl_os_port_irq_unlock(zepl_os_irq_key_t key) {
    (void) key;
    taskEXIT_CRITICAL();
}

int      zepl_os_port_msgq_init(zepl_os_msgq_t* queue, char* storage, size_t storage_size, size_t msg_size,
                                uint32_t max_msgs);
int      zepl_os_port_msgq_deinit(zepl_os_msgq_t* queue);
int      zepl_os_port_msgq_put(zepl_os_msgq_t* queue, const void* data, zepl_os_timeout_t timeout);
int      zepl_os_port_msgq_put_from_isr(zepl_os_msgq_t* queue, const void* data);
int      zepl_os_port_msgq_get(zepl_os_msgq_t* queue, void* data, zepl_os_timeout_t timeout);
int      zepl_os_port_msgq_purge(zepl_os_msgq_t* queue);
uint32_t zepl_os_port_msgq_num_used_get(zepl_os_msgq_t* queue);
int      zepl_os_port_msgq_get_attrs(zepl_os_msgq_t* queue, zepl_os_msgq_attrs_t* attrs);
int      zepl_os_port_msgq_wait_data(zepl_os_msgq_t* queue, zepl_os_timeout_t timeout);

static inline void* zepl_os_port_heap_alloc(size_t size) {
    return pvPortMalloc(size);
}

static inline void zepl_os_port_heap_free(void* ptr) {
    vPortFree(ptr);
}

int zepl_os_port_timer_init(zepl_os_timer_t* timer, zepl_os_timer_expiry_fn expiry, zepl_os_timer_stop_fn stop);
int zepl_os_port_timer_deinit(zepl_os_timer_t* timer);
int zepl_os_port_timer_start(zepl_os_timer_t* timer, zepl_os_timeout_t duration, zepl_os_timeout_t period);
int zepl_os_port_timer_stop(zepl_os_timer_t* timer);

static inline int64_t zepl_os_port_uptime_get(void) {
    return ((int64_t) xTaskGetTickCount() * 1000) / (int64_t) configTICK_RATE_HZ;
}

static inline uint32_t zepl_os_port_uptime_get_32(void) {
    return (uint32_t) zepl_os_port_uptime_get();
}

static inline zepl_os_deadline_t zepl_os_port_deadline_calc(zepl_os_timeout_t timeout) {
    zepl_os_deadline_t deadline;
    TickType_t         now;

    if (timeout == ZEPL_OS_PORT_FOREVER) {
        deadline.kind = ZEPL_OS_FR_DEADLINE_FOREVER;
        deadline.tick = 0;
        return deadline;
    }
    if (timeout == ZEPL_OS_PORT_NO_WAIT) {
        deadline.kind = ZEPL_OS_FR_DEADLINE_EXPIRED;
        deadline.tick = 0;
        return deadline;
    }
    now = xTaskGetTickCount();
    deadline.kind = ZEPL_OS_FR_DEADLINE_ABS;
    if ((TickType_t) (portMAX_DELAY - now) <= timeout) {
        deadline.tick = portMAX_DELAY - 1u;
    } else {
        deadline.tick = now + timeout;
    }
    return deadline;
}

static inline zepl_os_timeout_t zepl_os_port_deadline_timeout(zepl_os_deadline_t deadline) {
    TickType_t now;

    if (deadline.kind == ZEPL_OS_FR_DEADLINE_FOREVER) {
        return ZEPL_OS_PORT_FOREVER;
    }
    if (deadline.kind == ZEPL_OS_FR_DEADLINE_EXPIRED) {
        return ZEPL_OS_PORT_NO_WAIT;
    }
    now = xTaskGetTickCount();
    if (now >= deadline.tick) {
        return ZEPL_OS_PORT_NO_WAIT;
    }
    return deadline.tick - now;
}

static inline bool zepl_os_port_deadline_expired(zepl_os_deadline_t deadline) {
    if (deadline.kind == ZEPL_OS_FR_DEADLINE_FOREVER) {
        return false;
    }
    if (deadline.kind == ZEPL_OS_FR_DEADLINE_EXPIRED) {
        return true;
    }
    return xTaskGetTickCount() >= deadline.tick;
}

static inline uint64_t zepl_os_port_cycle_get_64(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0u;
    }
    return ((uint64_t) ts.tv_sec * 1000000000ull) + (uint64_t) ts.tv_nsec;
}

static inline uint32_t zepl_os_port_hw_cycles_per_sec(void) {
    return 1000000000u;
}

static inline void zepl_os_port_busy_wait(uint32_t usec) {
    uint64_t start = zepl_os_port_cycle_get_64();
    uint64_t need = (uint64_t) usec * 1000ull;

    while ((zepl_os_port_cycle_get_64() - start) < need) {
    }
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_get(const zepl_os_atomic_t* target) {
    return __atomic_load_n(target, __ATOMIC_SEQ_CST);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_set(zepl_os_atomic_t* target, zepl_os_atomic_val_t value) {
    return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_inc(zepl_os_atomic_t* target) {
    return __atomic_fetch_add(target, 1, __ATOMIC_SEQ_CST);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_dec(zepl_os_atomic_t* target) {
    return __atomic_fetch_sub(target, 1, __ATOMIC_SEQ_CST);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_add(zepl_os_atomic_t* target, zepl_os_atomic_val_t value) {
    return __atomic_fetch_add(target, value, __ATOMIC_SEQ_CST);
}

static inline zepl_os_atomic_val_t zepl_os_port_atomic_clear(zepl_os_atomic_t* target) {
    return __atomic_exchange_n(target, 0, __ATOMIC_SEQ_CST);
}

static inline bool zepl_os_port_atomic_cas(zepl_os_atomic_t* target, zepl_os_atomic_val_t old_val,
                                           zepl_os_atomic_val_t new_val) {
    zepl_os_atomic_val_t expected = old_val;

    return __atomic_compare_exchange_n(target, &expected, new_val, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

static inline bool zepl_os_port_atomic_test_and_set_bit(zepl_os_atomic_t* target, int bit) {
    zepl_os_atomic_val_t mask = (zepl_os_atomic_val_t) (1u << (unsigned int) bit);
    zepl_os_atomic_val_t old = __atomic_fetch_or(target, mask, __ATOMIC_SEQ_CST);

    return (old & mask) != 0;
}

static inline void zepl_os_port_atomic_clear_bit(zepl_os_atomic_t* target, int bit) {
    zepl_os_atomic_val_t mask = (zepl_os_atomic_val_t) (1u << (unsigned int) bit);

    (void) __atomic_fetch_and(target, (zepl_os_atomic_val_t) ~mask, __ATOMIC_SEQ_CST);
}

/** POSIX 定时器回调在定时器任务中执行，这里没有硬中断上下文。 */
static inline bool zepl_os_port_is_in_isr(void) {
    return false;
}

static inline uint16_t zepl_os_port_get_le16(const uint8_t* src) {
    return (uint16_t) ((uint16_t) src[0] | ((uint16_t) src[1] << 8));
}

static inline uint32_t zepl_os_port_get_le32(const uint8_t* src) {
    return (uint32_t) src[0] | ((uint32_t) src[1] << 8) | ((uint32_t) src[2] << 16) | ((uint32_t) src[3] << 24);
}

static inline void zepl_os_port_put_le16(uint8_t* dst, uint16_t value) {
    dst[0] = (uint8_t) value;
    dst[1] = (uint8_t) (value >> 8);
}

static inline void zepl_os_port_put_le32(uint8_t* dst, uint32_t value) {
    dst[0] = (uint8_t) value;
    dst[1] = (uint8_t) (value >> 8);
    dst[2] = (uint8_t) (value >> 16);
    dst[3] = (uint8_t) (value >> 24);
}

static inline int zepl_os_port_workq_start(zepl_os_workq_t* queue, zepl_os_stack_t* stack, size_t stack_size, int prio,
                                           const char* name) {
    (void) queue;
    (void) stack;
    (void) stack_size;
    (void) prio;
    (void) name;
    return -ENOTSUP;
}

static inline int zepl_os_port_dwork_init(zepl_os_dwork_t* dwork, zepl_os_dwork_fn_t handler) {
    (void) dwork;
    (void) handler;
    return -ENOTSUP;
}

static inline int zepl_os_port_dwork_schedule(zepl_os_dwork_t* dwork, zepl_os_timeout_t delay) {
    (void) dwork;
    (void) delay;
    return -ENOTSUP;
}

static inline int zepl_os_port_dwork_reschedule(zepl_os_workq_t* queue, zepl_os_dwork_t* dwork,
                                                zepl_os_timeout_t delay) {
    (void) queue;
    (void) dwork;
    (void) delay;
    return -ENOTSUP;
}

static inline int zepl_os_port_dwork_cancel_sync(zepl_os_dwork_t* dwork) {
    (void) dwork;
    return -ENOTSUP;
}

#ifdef __cplusplus
}
#endif

#endif /* ZEPL_OS_FREERTOS_H */
