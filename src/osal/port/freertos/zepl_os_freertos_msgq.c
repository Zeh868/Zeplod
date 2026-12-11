/**
 * @file zepl_os_freertos_msgq.c
 * @brief FreeRTOS 静态队列
 *
 * 不等待失败返回 -ENOMSG，等待后仍失败返回 -EAGAIN。
 * wait_data 使用 xQueuePeek，不取出消息。当前不在中断里时，from_isr 走 0 超时的普通接口。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    静态队列
 */

#include <zeplod/zepl_os/zepl_os.h>

#include <string.h>

/** 对象已初始化。全零控制块不是这个值。 */
#define ZEPL_OS_FR_OBJ_LIVE 1u

/**
 * @brief 把队列结果收成契约错误码。
 */
static int zepl_os_fr_queue_result(BaseType_t ok, zepl_os_timeout_t timeout) {
    if (ok == pdPASS) {
        return 0;
    }
    if (timeout == ZEPL_OS_NO_WAIT) {
        return -ENOMSG;
    }
    return -EAGAIN;
}

int zepl_os_port_msgq_init(zepl_os_msgq_t* queue, char* storage, size_t storage_size, size_t msg_size,
                           uint32_t max_msgs) {
    QueueHandle_t handle;

    if ((queue == NULL) || (storage == NULL) || (msg_size == 0u) || (max_msgs == 0u) ||
        (msg_size > ZEPL_OS_MSGQ_MAX_MSG_SIZE) || (storage_size < (msg_size * (size_t) max_msgs))) {
        return -EINVAL;
    }

    queue->state = 0u;
    handle = xQueueCreateStatic((UBaseType_t) max_msgs, (UBaseType_t) msg_size, (uint8_t*) storage, &queue->buffer);
    if (handle == NULL) {
        return -ENOMEM;
    }
    queue->handle = handle;
    queue->msg_size = msg_size;
    queue->max_msgs = max_msgs;
    queue->state = ZEPL_OS_FR_OBJ_LIVE;
    return 0;
}

int zepl_os_port_msgq_deinit(zepl_os_msgq_t* queue) {
    if (queue == NULL) {
        return -EINVAL;
    }
    if (queue->state == 0u) {
        return 0;
    }
    vQueueDelete(queue->handle);
    queue->handle = NULL;
    queue->state = 0u;
    return 0;
}

int zepl_os_port_msgq_put(zepl_os_msgq_t* queue, const void* data, zepl_os_timeout_t timeout) {
    if ((queue == NULL) || (data == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    return zepl_os_fr_queue_result(xQueueSend(queue->handle, data, timeout), timeout);
}

int zepl_os_port_msgq_put_from_isr(zepl_os_msgq_t* queue, const void* data) {
    BaseType_t ok;
    BaseType_t woken = pdFALSE;

    if ((queue == NULL) || (data == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    if (!zepl_os_is_in_isr()) {
        ok = xQueueSend(queue->handle, data, 0);
    } else {
        ok = xQueueSendFromISR(queue->handle, data, &woken);
        portYIELD_FROM_ISR(woken);
    }
    if (ok == pdPASS) {
        return 0;
    }
    return -ENOMSG;
}

int zepl_os_port_msgq_get(zepl_os_msgq_t* queue, void* data, zepl_os_timeout_t timeout) {
    if ((queue == NULL) || (data == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    return zepl_os_fr_queue_result(xQueueReceive(queue->handle, data, timeout), timeout);
}

int zepl_os_port_msgq_purge(zepl_os_msgq_t* queue) {
    if ((queue == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    if (xQueueReset(queue->handle) != pdPASS) {
        return -EIO;
    }
    return 0;
}

uint32_t zepl_os_port_msgq_num_used_get(zepl_os_msgq_t* queue) {
    if ((queue == NULL) || (queue->state == 0u)) {
        return 0u;
    }
    return (uint32_t) uxQueueMessagesWaiting(queue->handle);
}

int zepl_os_port_msgq_get_attrs(zepl_os_msgq_t* queue, zepl_os_msgq_attrs_t* attrs) {
    if ((queue == NULL) || (attrs == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    attrs->msg_size = queue->msg_size;
    attrs->max_msgs = queue->max_msgs;
    attrs->used_msgs = (uint32_t) uxQueueMessagesWaiting(queue->handle);
    return 0;
}

int zepl_os_port_msgq_wait_data(zepl_os_msgq_t* queue, zepl_os_timeout_t timeout) {
    uint8_t*   scratch;
    BaseType_t ok;

    if ((queue == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }

    scratch = pvPortMalloc(queue->msg_size);
    if (scratch == NULL) {
        return -ENOMEM;
    }
    ok = xQueuePeek(queue->handle, scratch, timeout);
    vPortFree(scratch);
    if (ok == pdPASS) {
        return 0;
    }
    return -EAGAIN;
}
