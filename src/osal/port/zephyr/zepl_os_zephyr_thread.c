/**
 * @file zepl_os_zephyr_thread.c
 * @brief Zephyr 线程入口跳板
 *
 * 公共入口是单参数函数。内核入口是三参数函数。跳板用一块桥接记录保存二者，
 * 不把函数指针强转成另一种入口类型。全零控制块没有桥接记录，反初始化直接返回。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    桥接槽与跳板
 */

#include <zeplod/zepl_os/port/zephyr/zepl_os_zephyr.h>

#include <stdbool.h>

/** 同时处于“已创建、尚未进入入口”的线程上限。 */
#define ZEPL_OS_ZEPHYR_BRIDGE_MAX 32

struct zepl_os_zephyr_bridge {
    zepl_os_thread_entry_t entry;
    void*                  arg;
    zepl_os_thread_t*      thread;
    bool                   used;
};

static struct zepl_os_zephyr_bridge g_zepl_os_zephyr_bridges[ZEPL_OS_ZEPHYR_BRIDGE_MAX];
static struct k_spinlock            g_zepl_os_zephyr_bridge_lock;

/**
 * @brief 按控制块查找桥接槽。调用方必须已持有桥接锁。
 */
static struct zepl_os_zephyr_bridge* zepl_os_zephyr_bridge_find(zepl_os_thread_t* thread) {
    int index;

    for (index = 0; index < ZEPL_OS_ZEPHYR_BRIDGE_MAX; index++) {
        if (g_zepl_os_zephyr_bridges[index].used && (g_zepl_os_zephyr_bridges[index].thread == thread)) {
            return &g_zepl_os_zephyr_bridges[index];
        }
    }
    return NULL;
}

/**
 * @brief 占用一个桥接槽。没有空槽时返回 NULL。
 */
static struct zepl_os_zephyr_bridge* zepl_os_zephyr_bridge_reserve(zepl_os_thread_t*      thread,
                                                                   zepl_os_thread_entry_t entry, void* arg) {
    k_spinlock_key_t              key = k_spin_lock(&g_zepl_os_zephyr_bridge_lock);
    struct zepl_os_zephyr_bridge* slot = NULL;
    int                           index;

    for (index = 0; index < ZEPL_OS_ZEPHYR_BRIDGE_MAX; index++) {
        if (!g_zepl_os_zephyr_bridges[index].used) {
            slot = &g_zepl_os_zephyr_bridges[index];
            slot->used = true;
            slot->thread = thread;
            slot->entry = entry;
            slot->arg = arg;
            break;
        }
    }
    k_spin_unlock(&g_zepl_os_zephyr_bridge_lock, key);
    return slot;
}

/**
 * @brief 按槽地址释放。槽不属于本表时忽略。
 */
static void zepl_os_zephyr_bridge_release(struct zepl_os_zephyr_bridge* slot) {
    k_spinlock_key_t key;

    if ((slot < &g_zepl_os_zephyr_bridges[0]) || (slot >= &g_zepl_os_zephyr_bridges[ZEPL_OS_ZEPHYR_BRIDGE_MAX])) {
        return;
    }
    key = k_spin_lock(&g_zepl_os_zephyr_bridge_lock);
    slot->used = false;
    slot->entry = NULL;
    slot->arg = NULL;
    slot->thread = NULL;
    k_spin_unlock(&g_zepl_os_zephyr_bridge_lock, key);
}

void zepl_os_thread_trampoline(void* bridge, void* unused_a, void* unused_b) {
    struct zepl_os_zephyr_bridge* slot = bridge;
    zepl_os_thread_entry_t        entry = NULL;
    void*                         arg = NULL;

    (void) unused_a;
    (void) unused_b;
    if (slot != NULL) {
        k_spinlock_key_t key = k_spin_lock(&g_zepl_os_zephyr_bridge_lock);

        entry = slot->entry;
        arg = slot->arg;
        slot->used = false;
        slot->entry = NULL;
        slot->arg = NULL;
        slot->thread = NULL;
        k_spin_unlock(&g_zepl_os_zephyr_bridge_lock, key);
    }
    if (entry != NULL) {
        entry(arg);
    }
}

zepl_os_thread_id_t zepl_os_zephyr_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack, size_t stack_size,
                                                 zepl_os_thread_entry_t entry, void* arg, int prio,
                                                 zepl_os_timeout_t delay) {
    struct zepl_os_zephyr_bridge* slot;
    zepl_os_thread_id_t           id;

    if ((thread == NULL) || (stack == NULL) || (entry == NULL) || (stack_size == 0u)) {
        return NULL;
    }
    slot = zepl_os_zephyr_bridge_reserve(thread, entry, arg);
    if (slot == NULL) {
        return NULL;
    }
    id = k_thread_create(thread, stack, stack_size, zepl_os_thread_trampoline, slot, NULL, NULL, prio, 0, delay);
    if (id == NULL) {
        zepl_os_zephyr_bridge_release(slot);
    }
    return id;
}

int zepl_os_zephyr_thread_deinit(zepl_os_thread_t* thread) {
    k_spinlock_key_t              key;
    struct zepl_os_zephyr_bridge* slot;

    if (thread == NULL) {
        return -EINVAL;
    }
    key = k_spin_lock(&g_zepl_os_zephyr_bridge_lock);
    slot = zepl_os_zephyr_bridge_find(thread);
    if (slot != NULL) {
        slot->used = false;
        slot->entry = NULL;
        slot->arg = NULL;
        slot->thread = NULL;
    }
    k_spin_unlock(&g_zepl_os_zephyr_bridge_lock, key);
    return 0;
}
