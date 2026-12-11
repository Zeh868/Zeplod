/**
 * @file zepl_os_msgq.h
 * @brief 定长消息队列
 *
 * 存储由调用方提供。`zepl_os_msgq_wait_data` 只等待，不取出消息；返回成功后必须再调用获取，
 * 并以获取的结果为准。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    消息队列接口
 */

#ifndef ZEPL_OS_MSGQ_H
#define ZEPL_OS_MSGQ_H

#include "zepl_os_types.h"

/** 计算队列存储字节数。消息过大时不能通过编译。结果是整型常量表达式。 */
#define ZEPL_OS_MSGQ_STORAGE_SIZE(msg_size, count) ZEPL_OS_PORT_MSGQ_STORAGE_SIZE(msg_size, count)

/**
 * @brief 初始化消息队列
 *
 * @param queue 控制块，不可为 NULL
 * @param storage 调用方存储，不可为 NULL
 * @param storage_size 存储字节数
 * @param msg_size 单条消息字节数
 * @param max_msgs 容量
 * @return 成功；参数无效
 */
static inline int zepl_os_msgq_init(zepl_os_msgq_t* queue, char* storage, size_t storage_size, size_t msg_size,
                                    uint32_t max_msgs) {
    return zepl_os_port_msgq_init(queue, storage, storage_size, msg_size, max_msgs);
}

/**
 * @brief 反初始化消息队列。对全零控制块为空操作。
 *
 * @param queue 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_msgq_deinit(zepl_os_msgq_t* queue) {
    return zepl_os_port_msgq_deinit(queue);
}

/**
 * @brief 发送消息
 *
 * @param queue 控制块，不可为 NULL
 * @param data 消息副本来源，不可为 NULL
 * @param timeout 队列满时的等待上限
 * @return 成功；不等待且已满；等待后仍满
 */
static inline int zepl_os_msgq_put(zepl_os_msgq_t* queue, const void* data, zepl_os_timeout_t timeout) {
    return zepl_os_port_msgq_put(queue, data, timeout);
}

/**
 * @brief 发送消息且不阻塞
 *
 * 线程、定时器回调和硬中断都可调用。
 *
 * @param queue 控制块，不可为 NULL
 * @param data 消息副本来源，不可为 NULL
 * @return 成功；队列已满
 */
static inline int zepl_os_msgq_put_from_isr(zepl_os_msgq_t* queue, const void* data) {
    return zepl_os_port_msgq_put_from_isr(queue, data);
}

/**
 * @brief 取出一条消息
 *
 * @param queue 控制块，不可为 NULL
 * @param data 输出缓冲，不可为 NULL
 * @param timeout 队列空时的等待上限
 * @return 成功；不等待且为空；等待后仍空
 */
static inline int zepl_os_msgq_get(zepl_os_msgq_t* queue, void* data, zepl_os_timeout_t timeout) {
    return zepl_os_port_msgq_get(queue, data, timeout);
}

/**
 * @brief 丢弃尚未读出的消息
 *
 * @param queue 控制块，不可为 NULL
 * @return 成功
 */
static inline int zepl_os_msgq_purge(zepl_os_msgq_t* queue) {
    return zepl_os_port_msgq_purge(queue);
}

/**
 * @brief 当前队列中的消息数。线程和中断都可调用。
 *
 * @param queue 控制块，不可为 NULL
 * @return 消息数
 */
static inline uint32_t zepl_os_msgq_num_used_get(zepl_os_msgq_t* queue) {
    return zepl_os_port_msgq_num_used_get(queue);
}

/**
 * @brief 读取队列属性快照
 *
 * @param queue 控制块，不可为 NULL
 * @param attrs 输出，不可为 NULL。含消息大小、容量和已用数
 * @return 成功；参数无效
 */
static inline int zepl_os_msgq_get_attrs(zepl_os_msgq_t* queue, zepl_os_msgq_attrs_t* attrs) {
    return zepl_os_port_msgq_get_attrs(queue, attrs);
}

/**
 * @brief 等待队列出现过数据，但不消费
 *
 * 返回成功只表示等待期间出现过数据。调用方必须重新获取，并以获取结果为准。
 *
 * @param queue 控制块，不可为 NULL
 * @param timeout 等待上限
 * @return 等待期间出现过数据；超时
 */
static inline int zepl_os_msgq_wait_data(zepl_os_msgq_t* queue, zepl_os_timeout_t timeout) {
    return zepl_os_port_msgq_wait_data(queue, timeout);
}

#endif /* ZEPL_OS_MSGQ_H */
