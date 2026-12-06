/**
 * @file test_osal_conformance.c
 * @brief OSAL 在默认 port 上的契约测试
 *
 * 覆盖 §4.4 的线程标识、同步、队列、内存、定时器、时间、原子、字节序、延迟工作和五类全零反初始化。
 * @author zeh
 * @version 1.1
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.1     zeh    补线程标识、截止时间换算、让出与私有工作队列
 * 2026-12-06 1.0     zeh    一致性用例
 */

#include <zepl_test.h>

#include <string.h>

#include <zeplod/zepl_os/zepl_os.h>

static zepl_os_atomic_t    g_atomic_value = ZEPL_OS_ATOMIC_INIT(0);
static zepl_os_thread_id_t g_worker_self_id;

ZEPL_OS_STACK_DEFINE(g_worker_stack, 2048);
ZEPL_OS_SLAB_DEFINE(g_osal_slab, 32, 2, sizeof(void*));
#if ZEPL_OS_HAS_DWORK
ZEPL_OS_STACK_DEFINE(g_osal_workq_stack, 2048);
static zepl_os_workq_t g_osal_workq;
#endif

static void worker_give(void* arg) {
    g_worker_self_id = zepl_os_thread_self();
    zepl_os_sem_give((zepl_os_sem_t*) arg);
}

struct self_join_ctx {
    zepl_os_thread_t* thread;
    int               result;
};

static void worker_self_join(void* arg) {
    struct self_join_ctx* ctx = arg;

    ctx->result = zepl_os_thread_join(ctx->thread, ZEPL_OS_NO_WAIT);
}

static zepl_os_sem_t* g_timer_sem;

static void timer_expiry(zepl_os_timer_t* timer) {
    (void) timer;
    zepl_os_sem_give_from_isr(g_timer_sem);
}

static zepl_os_sem_t* g_dwork_sem;

static void dwork_expiry(zepl_os_work_t* work) {
    (void) work;
    zepl_os_sem_give(g_dwork_sem);
}

ZTEST(osal_conformance, test_deinit_zero_is_idempotent) {
    zepl_os_thread_t thread;
    zepl_os_mutex_t  mutex;
    zepl_os_sem_t    sem;
    zepl_os_msgq_t   queue;
    zepl_os_timer_t  timer;

    memset(&thread, 0, sizeof(thread));
    memset(&mutex, 0, sizeof(mutex));
    memset(&sem, 0, sizeof(sem));
    memset(&queue, 0, sizeof(queue));
    memset(&timer, 0, sizeof(timer));

    zassert_ok(zepl_os_thread_deinit(&thread));
    zassert_ok(zepl_os_thread_deinit(&thread));
    zassert_ok(zepl_os_mutex_deinit(&mutex));
    zassert_ok(zepl_os_mutex_deinit(&mutex));
    zassert_ok(zepl_os_sem_deinit(&sem));
    zassert_ok(zepl_os_sem_deinit(&sem));
    zassert_ok(zepl_os_msgq_deinit(&queue));
    zassert_ok(zepl_os_msgq_deinit(&queue));
    zassert_ok(zepl_os_timer_deinit(&timer));
    zassert_ok(zepl_os_timer_deinit(&timer));
}

ZTEST(osal_conformance, test_thread_sync_and_join) {
    zepl_os_thread_t     thread;
    zepl_os_thread_t     blank;
    zepl_os_sem_t        sem;
    zepl_os_thread_id_t  id;
    struct self_join_ctx self_join = {0};
    int64_t              before;

    memset(&blank, 0, sizeof(blank));
    zassert_true(zepl_os_thread_get_id(&blank) != zepl_os_thread_self());

    zassert_ok(zepl_os_sem_init(&sem, 0u, 1u));
    id = zepl_os_thread_create(&thread, g_worker_stack, ZEPL_OS_STACK_SIZEOF(g_worker_stack), worker_give, &sem, 5,
                               ZEPL_OS_FOREVER);
    zassert_not_null(id);
    zassert_true(zepl_os_thread_get_id(&thread) == id);
    zassert_true((zepl_os_thread_set_name(&thread, "osal_worker") == 0) ||
                 (zepl_os_thread_set_name(&thread, "osal_worker") == -ENOTSUP));
    zassert_ok(zepl_os_thread_start(&thread));
    zassert_ok(zepl_os_sem_take(&sem, ZEPL_OS_MS(1000)));
    zassert_true(g_worker_self_id == id);
    zassert_true(zepl_os_thread_self() != id);
    zepl_os_thread_yield();
    zassert_ok(zepl_os_thread_join(&thread, ZEPL_OS_MS(1000)));
    zassert_ok(zepl_os_thread_deinit(&thread));
    zassert_true(zepl_os_thread_get_id(&thread) != zepl_os_thread_self());
    zassert_ok(zepl_os_sem_deinit(&sem));

    self_join.thread = &thread;
    self_join.result = 0;
    id = zepl_os_thread_create(&thread, g_worker_stack, ZEPL_OS_STACK_SIZEOF(g_worker_stack), worker_self_join,
                               &self_join, 5, ZEPL_OS_NO_WAIT);
    zassert_not_null(id);
    zassert_ok(zepl_os_thread_join(&thread, ZEPL_OS_MS(1000)));
    zassert_equal(self_join.result, -EDEADLK);
    zassert_ok(zepl_os_thread_deinit(&thread));

    before = zepl_os_uptime_get();
    zepl_os_thread_sleep(ZEPL_OS_MS(20));
    zassert_true(zepl_os_uptime_get() >= before);
    zassert_false(zepl_os_is_in_isr());
}

ZTEST(osal_conformance, test_mutex_sem_and_locks) {
    zepl_os_mutex_t        mutex;
    zepl_os_sem_t          sem;
    zepl_os_spinlock_t     spin = {0};
    zepl_os_spinlock_key_t spin_key;
    zepl_os_irq_key_t      irq_key;

    zassert_ok(zepl_os_mutex_init(&mutex));
    zassert_ok(zepl_os_mutex_lock(&mutex, ZEPL_OS_MS(100)));
    zassert_ok(zepl_os_mutex_unlock(&mutex));
    zassert_ok(zepl_os_mutex_deinit(&mutex));

    zassert_ok(zepl_os_sem_init(&sem, 1u, 1u));
    zassert_ok(zepl_os_sem_take(&sem, ZEPL_OS_NO_WAIT));
    zassert_equal(zepl_os_sem_take(&sem, ZEPL_OS_NO_WAIT), -EAGAIN);
    zepl_os_sem_give(&sem);
    zassert_ok(zepl_os_sem_take(&sem, ZEPL_OS_NO_WAIT));
    zepl_os_sem_reset(&sem);
    zassert_ok(zepl_os_sem_deinit(&sem));

    spin_key = zepl_os_spin_lock(&spin);
    zepl_os_spin_unlock(&spin, spin_key);
    irq_key = zepl_os_irq_lock();
    zepl_os_irq_unlock(irq_key);
}

ZTEST(osal_conformance, test_msgq_wait_and_purge) {
    uint8_t              storage[ZEPL_OS_MSGQ_STORAGE_SIZE(sizeof(uint32_t), 2)];
    zepl_os_msgq_t       queue;
    zepl_os_msgq_attrs_t attrs;
    uint32_t             in = 0x11223344u;
    uint32_t             out = 0u;

    zassert_ok(zepl_os_msgq_init(&queue, (char*) storage, sizeof(storage), sizeof(in), 2u));
    zassert_equal(zepl_os_msgq_get(&queue, &out, ZEPL_OS_NO_WAIT), -ENOMSG);
    zassert_equal(zepl_os_msgq_wait_data(&queue, ZEPL_OS_MS(1)), -EAGAIN);
    zassert_ok(zepl_os_msgq_put(&queue, &in, ZEPL_OS_NO_WAIT));
    zassert_equal(zepl_os_msgq_num_used_get(&queue), 1u);
    zassert_ok(zepl_os_msgq_wait_data(&queue, ZEPL_OS_NO_WAIT));
    zassert_ok(zepl_os_msgq_get(&queue, &out, ZEPL_OS_NO_WAIT));
    zassert_equal(out, in);
    zassert_ok(zepl_os_msgq_put_from_isr(&queue, &in));
    zassert_ok(zepl_os_msgq_purge(&queue));
    zassert_equal(zepl_os_msgq_num_used_get(&queue), 0u);
    zassert_ok(zepl_os_msgq_get_attrs(&queue, &attrs));
    zassert_equal(attrs.msg_size, sizeof(in));
    zassert_equal(attrs.max_msgs, 2u);
    zassert_ok(zepl_os_msgq_deinit(&queue));
}

ZTEST(osal_conformance, test_mem_timer_time_atomic_dwork) {
    void*                block = NULL;
    void*                heap;
    zepl_os_timer_t      timer;
    zepl_os_sem_t        timer_sem;
    zepl_os_dwork_t      dwork;
    zepl_os_sem_t        dwork_sem;
    uint8_t              raw[4];
    zepl_os_deadline_t   deadline;
    zepl_os_timeout_t    left;
    zepl_os_atomic_val_t old;

    zassert_ok(zepl_os_slab_alloc(&g_osal_slab, &block, ZEPL_OS_NO_WAIT));
    zassert_not_null(block);
    zassert_equal(zepl_os_slab_num_used_get(&g_osal_slab), 1u);
    zepl_os_slab_free(&g_osal_slab, block);
    zassert_equal(zepl_os_slab_num_free_get(&g_osal_slab), 2u);

    heap = zepl_os_heap_alloc(16u);
    zassert_not_null(heap);
    zepl_os_heap_free(heap);

    zassert_ok(zepl_os_sem_init(&timer_sem, 0u, 1u));
    g_timer_sem = &timer_sem;
    zassert_ok(zepl_os_timer_init(&timer, timer_expiry, NULL));
    zassert_ok(zepl_os_timer_start(&timer, ZEPL_OS_MS(10), ZEPL_OS_NO_WAIT));
    zassert_ok(zepl_os_sem_take(&timer_sem, ZEPL_OS_MS(1000)));
    zassert_ok(zepl_os_timer_stop(&timer));
    zassert_ok(zepl_os_timer_deinit(&timer));
    zassert_ok(zepl_os_sem_deinit(&timer_sem));

    deadline = zepl_os_deadline_calc(ZEPL_OS_SEC(60));
    left = zepl_os_deadline_timeout(deadline);
    zassert_false(ZEPL_OS_TIMEOUT_EQ(left, ZEPL_OS_NO_WAIT));
    zassert_false(zepl_os_deadline_expired(deadline));
    zassert_true(zepl_os_uptime_get_32() > 0u || zepl_os_uptime_get() >= 0);
#if ZEPL_OS_HAS_CYCLE64
    zassert_true(zepl_os_hw_cycles_per_sec() > 0u);
    (void) zepl_os_cycle_get_64();
#endif
#if ZEPL_OS_HAS_BUSY_WAIT
    zepl_os_busy_wait(10u);
#endif

    old = zepl_os_atomic_set(&g_atomic_value, 3);
    zassert_equal(old, 0);
    zassert_true(zepl_os_atomic_cas(&g_atomic_value, 3, 4));
    zassert_false(zepl_os_atomic_cas(&g_atomic_value, 3, 9));
    zassert_equal(zepl_os_atomic_get(&g_atomic_value), 4);
    (void) zepl_os_atomic_inc(&g_atomic_value);
    (void) zepl_os_atomic_dec(&g_atomic_value);
    (void) zepl_os_atomic_add(&g_atomic_value, 0);
    zassert_false(zepl_os_atomic_test_and_set_bit(&g_atomic_value, 8));
    zepl_os_atomic_clear_bit(&g_atomic_value, 8);
    (void) zepl_os_atomic_clear(&g_atomic_value);

    zepl_os_put_le16(raw, 0x1234u);
    zassert_equal(zepl_os_get_le16(raw), 0x1234u);
    zepl_os_put_le32(raw, 0x89abcdefu);
    zassert_equal(zepl_os_get_le32(raw), 0x89abcdefu);

#if ZEPL_OS_HAS_DWORK
    zassert_ok(zepl_os_sem_init(&dwork_sem, 0u, 1u));
    g_dwork_sem = &dwork_sem;
    zassert_ok(zepl_os_dwork_init(&dwork, dwork_expiry));
    zassert_true(zepl_os_dwork_schedule(&dwork, ZEPL_OS_MS(10)) >= 0);
    zassert_ok(zepl_os_sem_take(&dwork_sem, ZEPL_OS_MS(1000)));
    zassert_ok(zepl_os_dwork_cancel_sync(&dwork));

    {
        zepl_os_dwork_t queued;

        memset(&g_osal_workq, 0, sizeof(g_osal_workq));
        zassert_ok(zepl_os_workq_start(&g_osal_workq, g_osal_workq_stack, ZEPL_OS_STACK_SIZEOF(g_osal_workq_stack), 5,
                                       "osal_wq"));
        zassert_ok(zepl_os_dwork_init(&queued, dwork_expiry));
        zassert_true(zepl_os_dwork_reschedule(&g_osal_workq, &queued, ZEPL_OS_MS(10)) >= 0);
        zassert_ok(zepl_os_sem_take(&dwork_sem, ZEPL_OS_MS(1000)));
        zassert_ok(zepl_os_dwork_cancel_sync(&queued));
    }
    zassert_ok(zepl_os_sem_deinit(&dwork_sem));
#else
    (void) dwork;
    (void) dwork_sem;
    (void) dwork_expiry;
#endif
}

ZTEST_SUITE(osal_conformance, NULL, NULL, NULL, NULL, NULL);
