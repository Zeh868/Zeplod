/**
 * @file zepl_os_sync.h
 * @brief 互斥锁、信号量、自旋锁与中断锁
 *
 * 互斥锁不可重入，带优先级继承。未标注中断安全的接口只允许线程上下文。
 * 带中断后缀的给予在线程、定时器回调和硬中断里都不阻塞。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    同步接口
 */

#ifndef ZEPL_OS_SYNC_H
#define ZEPL_OS_SYNC_H

#include "zepl_os_types.h"

/** 静态初始化互斥锁。 */
#define ZEPL_OS_MUTEX_DEFINE(name)               ZEPL_OS_PORT_MUTEX_DEFINE(name)
/** 静态初始化信号量。 */
#define ZEPL_OS_SEM_DEFINE(name, initial, limit) ZEPL_OS_PORT_SEM_DEFINE(name, initial, limit)
/** 信号量不设计数上限。 */
#define ZEPL_OS_SEM_MAX_LIMIT                    ZEPL_OS_PORT_SEM_MAX_LIMIT

/**
 * @brief 初始化互斥锁
 *
 * @param mutex 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_mutex_init(zepl_os_mutex_t* mutex) {
    return zepl_os_port_mutex_init(mutex);
}

/**
 * @brief 反初始化互斥锁
 *
 * 对全零控制块为空操作。禁止在持锁时调用。
 *
 * @param mutex 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_mutex_deinit(zepl_os_mutex_t* mutex) {
    return zepl_os_port_mutex_deinit(mutex);
}

/**
 * @brief 获取互斥锁
 *
 * @param mutex 控制块，不可为 NULL
 * @param timeout 等待上限
 * @return 成功；超时
 */
static inline int zepl_os_mutex_lock(zepl_os_mutex_t* mutex, zepl_os_timeout_t timeout) {
    return zepl_os_port_mutex_lock(mutex, timeout);
}

/**
 * @brief 释放互斥锁
 *
 * @param mutex 控制块，不可为 NULL
 * @return 成功；当前线程未持有
 */
static inline int zepl_os_mutex_unlock(zepl_os_mutex_t* mutex) {
    return zepl_os_port_mutex_unlock(mutex);
}

/**
 * @brief 初始化信号量
 *
 * @param sem 控制块，不可为 NULL
 * @param initial 初始计数
 * @param limit 最大计数，可用不设上限的宏
 * @return 成功；参数无效
 */
static inline int zepl_os_sem_init(zepl_os_sem_t* sem, unsigned int initial, unsigned int limit) {
    return zepl_os_port_sem_init(sem, initial, limit);
}

/**
 * @brief 反初始化信号量。对全零控制块为空操作。
 *
 * @param sem 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_sem_deinit(zepl_os_sem_t* sem) {
    return zepl_os_port_sem_deinit(sem);
}

/**
 * @brief 给予信号量。只在线程上下文调用。
 *
 * @param sem 控制块，不可为 NULL
 */
static inline void zepl_os_sem_give(zepl_os_sem_t* sem) {
    zepl_os_port_sem_give(sem);
}

/**
 * @brief 给予信号量，线程与中断上下文均不阻塞
 *
 * @param sem 控制块，不可为 NULL
 */
static inline void zepl_os_sem_give_from_isr(zepl_os_sem_t* sem) {
    zepl_os_port_sem_give_from_isr(sem);
}

/**
 * @brief 获取信号量
 *
 * @param sem 控制块，不可为 NULL
 * @param timeout 等待上限
 * @return 成功；暂时不可得或超时
 */
static inline int zepl_os_sem_take(zepl_os_sem_t* sem, zepl_os_timeout_t timeout) {
    return zepl_os_port_sem_take(sem, timeout);
}

/**
 * @brief 把信号量计数清零
 *
 * @param sem 控制块，不可为 NULL
 */
static inline void zepl_os_sem_reset(zepl_os_sem_t* sem) {
    zepl_os_port_sem_reset(sem);
}

/**
 * @brief 进入自旋锁临界区
 *
 * 临界区必须很短，不可重入。线程和中断都可调用。
 *
 * @param lock 锁，不可为 NULL
 * @return 恢复时要交回的钥匙
 */
static inline zepl_os_spinlock_key_t zepl_os_spin_lock(zepl_os_spinlock_t* lock) {
    return zepl_os_port_spin_lock(lock);
}

/**
 * @brief 离开自旋锁临界区
 *
 * @param lock 锁，不可为 NULL
 * @param key `zepl_os_spin_lock` 返回的钥匙
 */
static inline void zepl_os_spin_unlock(zepl_os_spinlock_t* lock, zepl_os_spinlock_key_t key) {
    zepl_os_port_spin_unlock(lock, key);
}

/**
 * @brief 关闭中断
 *
 * 只保护与中断共享的少量数据。
 *
 * @return 恢复时要交回的钥匙
 */
static inline zepl_os_irq_key_t zepl_os_irq_lock(void) {
    return zepl_os_port_irq_lock();
}

/**
 * @brief 恢复中断
 *
 * @param key `zepl_os_irq_lock` 返回的钥匙
 */
static inline void zepl_os_irq_unlock(zepl_os_irq_key_t key) {
    zepl_os_port_irq_unlock(key);
}

#endif /* ZEPL_OS_SYNC_H */
