/**
 * @file zepl_os_msgq_notify.h
 * @brief 二值通知消息队列
 *
 * 调用方必须已经定义 `zepl_os_sem_t` 与 `zepl_os_timeout_t`。
 * 等待数据只消费通知，不取出消息；空队列无论是否等待都返回暂时不可得。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    通知队列类型
 */

#ifndef ZEPL_OS_MSGQ_NOTIFY_H
#define ZEPL_OS_MSGQ_NOTIFY_H

#include <stddef.h>
#include <stdint.h>

typedef struct zepl_os_msgq {
    uint8_t       state;
    uint8_t*      storage;
    size_t        msg_size;
    uint32_t      max_msgs;
    uint32_t      head;
    uint32_t      tail;
    uint32_t      used;
    zepl_os_sem_t items;
    zepl_os_sem_t notify;
    zepl_os_sem_t space;
} zepl_os_msgq_t;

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

#endif /* ZEPL_OS_MSGQ_NOTIFY_H */
