/**
 * @file zepl_os_thread.h
 * @brief 线程创建、汇合与栈
 *
 * 入口函数只有一个指针参数。栈大小单位是字节。两套栈宏必须成对使用，不能交叉。
 * 线程只协作退出，本接口不承诺强制终止。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    线程接口
 */

#ifndef ZEPL_OS_THREAD_H
#define ZEPL_OS_THREAD_H

#include "zepl_os_types.h"

/** 定义一块线程栈。大小单位是字节。与 `ZEPL_OS_STACK_SIZEOF` 成对使用。 */
#define ZEPL_OS_STACK_DEFINE(name, size)              ZEPL_OS_PORT_STACK_DEFINE(name, size)
/** 定义线程栈数组。 */
#define ZEPL_OS_STACK_ARRAY_DEFINE(name, count, size) ZEPL_OS_PORT_STACK_ARRAY_DEFINE(name, count, size)
/** 取 `ZEPL_OS_STACK_DEFINE` 所定义栈的字节数。 */
#define ZEPL_OS_STACK_SIZEOF(name)                    ZEPL_OS_PORT_STACK_SIZEOF(name)
/** 定义结构体内嵌栈。与 `ZEPL_OS_KSTACK_SIZEOF` 成对使用。 */
#define ZEPL_OS_KSTACK_MEMBER(name, size)             ZEPL_OS_PORT_KSTACK_MEMBER(name, size)
/** 取内嵌栈的字节数。 */
#define ZEPL_OS_KSTACK_SIZEOF(name)                   ZEPL_OS_PORT_KSTACK_SIZEOF(name)

/**
 * @brief 创建线程
 *
 * 只在线程上下文调用。`delay` 为永久等待时线程保持挂起，需再调用启动。
 * 优先级数值小者优先。失败返回 NULL。
 *
 * @param thread 控制块，不可为 NULL
 * @param stack 栈，不可为 NULL
 * @param stack_size 栈字节数，取成对宏的结果
 * @param entry 单参数入口，不可为 NULL
 * @param arg 传给入口的指针，可为 NULL
 * @param prio 逻辑优先级
 * @param delay 启动前延迟；永久等待表示挂起创建
 * @return 线程标识；参数无效或桥接槽耗尽时返回 NULL
 */
static inline zepl_os_thread_id_t zepl_os_thread_create(zepl_os_thread_t* thread, zepl_os_stack_t* stack,
                                                        size_t stack_size, zepl_os_thread_entry_t entry, void* arg,
                                                        int prio, zepl_os_timeout_t delay) {
    return zepl_os_port_thread_create(thread, stack, stack_size, entry, arg, prio, delay);
}

/**
 * @brief 启动挂起态线程
 *
 * @param thread 控制块，不可为 NULL
 * @return 成功返回 0
 */
static inline int zepl_os_thread_start(zepl_os_thread_t* thread) {
    return zepl_os_port_thread_start(thread);
}

/**
 * @brief 等待线程退出
 *
 * 成功后可以立刻复用控制块，也可以反初始化。可重复汇合。汇合自己返回死锁错误。
 *
 * @param thread 控制块，不可为 NULL
 * @param timeout 等待上限
 * @return 已经退出；超时；汇合自己
 */
static inline int zepl_os_thread_join(zepl_os_thread_t* thread, zepl_os_timeout_t timeout) {
    return zepl_os_port_thread_join(thread, timeout);
}

/**
 * @brief 反初始化线程对象
 *
 * 对全零、尚未创建的控制块为空操作并返回 0。已汇合的线程可调用。
 *
 * @param thread 控制块，不可为 NULL
 * @return 成功；参数无效
 */
static inline int zepl_os_thread_deinit(zepl_os_thread_t* thread) {
    return zepl_os_port_thread_deinit(thread);
}

/**
 * @brief 取控制块对应的线程标识
 *
 * 未创建或已反初始化的控制块，其标识不等于任何存活线程的自身标识。
 *
 * @param thread 控制块，不可为 NULL
 * @return 线程标识
 */
static inline zepl_os_thread_id_t zepl_os_thread_get_id(zepl_os_thread_t* thread) {
    return zepl_os_port_thread_get_id(thread);
}

/**
 * @brief 取当前线程标识
 *
 * 主线程和框架外创建的线程也能拿到可比较的标识。
 *
 * @return 当前线程标识
 */
static inline zepl_os_thread_id_t zepl_os_thread_self(void) {
    return zepl_os_port_thread_self();
}

/**
 * @brief 设置线程名
 *
 * @param thread 控制块，不可为 NULL
 * @param name 名称，不可为 NULL
 * @return 成功；当前 port 不能命名
 */
static inline int zepl_os_thread_set_name(zepl_os_thread_t* thread, const char* name) {
    return zepl_os_port_thread_set_name(thread, name);
}

/** @brief 让出处理器。只在线程上下文调用。 */
static inline void zepl_os_thread_yield(void) {
    zepl_os_port_thread_yield();
}

/**
 * @brief 按超时值休眠
 *
 * @param timeout 休眠时长。非零超时不会被当成不等待
 */
static inline void zepl_os_thread_sleep(zepl_os_timeout_t timeout) {
    zepl_os_port_thread_sleep(timeout);
}

#endif /* ZEPL_OS_THREAD_H */
