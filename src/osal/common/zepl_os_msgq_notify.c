/**
 * @file zepl_os_msgq_notify.c
 * @brief 二值通知消息队列
 *
 * `notify` 的上限是 1。`wait_data` 成功后消息仍留在环里，空队列返回暂时不可得。
 * 中断路径只复制并给出信号，不调用会阻塞的获取。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    通知队列
 */

#include <zeplod/zepl_os/zepl_os.h>

#include <string.h>

/**
 * @brief 在锁内写入一条消息。调用方已经确认还有空位。
 */
static void zepl_os_notify_write(zepl_os_msgq_t* queue, const void* data) {
    uint8_t* slot = queue->storage + ((size_t) queue->tail * queue->msg_size);

    memcpy(slot, data, queue->msg_size);
    queue->tail++;
    if (queue->tail >= queue->max_msgs) {
        queue->tail = 0u;
    }
    queue->used++;
}

/**
 * @brief 在锁内读出一条消息。调用方已经确认队列非空。
 */
static void zepl_os_notify_read(zepl_os_msgq_t* queue, void* data) {
    uint8_t* slot = queue->storage + ((size_t) queue->head * queue->msg_size);

    memcpy(data, slot, queue->msg_size);
    queue->head++;
    if (queue->head >= queue->max_msgs) {
        queue->head = 0u;
    }
    queue->used--;
}

int zepl_os_port_msgq_init(zepl_os_msgq_t* queue, char* storage, size_t storage_size, size_t msg_size,
                           uint32_t max_msgs) {
    int rc;

    if ((queue == NULL) || (storage == NULL) || (msg_size == 0u) || (max_msgs == 0u) || (msg_size > 65535u) ||
        (storage_size < (msg_size * (size_t) max_msgs))) {
        return -EINVAL;
    }

    queue->state = 0u;
    queue->storage = (uint8_t*) storage;
    queue->msg_size = msg_size;
    queue->max_msgs = max_msgs;
    queue->head = 0u;
    queue->tail = 0u;
    queue->used = 0u;

    rc = zepl_os_sem_init(&queue->items, 0u, max_msgs);
    if (rc != 0) {
        return rc;
    }
    rc = zepl_os_sem_init(&queue->notify, 0u, 1u);
    if (rc != 0) {
        return rc;
    }
    rc = zepl_os_sem_init(&queue->space, 0u, 1u);
    if (rc != 0) {
        return rc;
    }
    queue->state = 1u;
    return 0;
}

int zepl_os_port_msgq_deinit(zepl_os_msgq_t* queue) {
    int rc;

    if (queue == NULL) {
        return -EINVAL;
    }
    if (queue->state == 0u) {
        return 0;
    }
    rc = zepl_os_sem_deinit(&queue->items);
    if (rc != 0) {
        return rc;
    }
    rc = zepl_os_sem_deinit(&queue->notify);
    if (rc != 0) {
        return rc;
    }
    rc = zepl_os_sem_deinit(&queue->space);
    if (rc != 0) {
        return rc;
    }
    queue->state = 0u;
    return 0;
}

int zepl_os_port_msgq_put(zepl_os_msgq_t* queue, const void* data, zepl_os_timeout_t timeout) {
    zepl_os_deadline_t deadline;
    int                rc;

    if ((queue == NULL) || (data == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }

    deadline = zepl_os_deadline_calc(timeout);
    for (;;) {
        zepl_os_irq_key_t key = zepl_os_irq_lock();

        if (queue->used < queue->max_msgs) {
            zepl_os_notify_write(queue, data);
            zepl_os_irq_unlock(key);
            zepl_os_sem_give(&queue->items);
            zepl_os_sem_give(&queue->notify);
            return 0;
        }
        zepl_os_irq_unlock(key);

        if (ZEPL_OS_TIMEOUT_EQ(timeout, ZEPL_OS_NO_WAIT) || zepl_os_deadline_expired(deadline)) {
            if (ZEPL_OS_TIMEOUT_EQ(timeout, ZEPL_OS_NO_WAIT)) {
                return -ENOMSG;
            }
            return -EAGAIN;
        }
        rc = zepl_os_sem_take(&queue->space, zepl_os_deadline_timeout(deadline));
        if (rc != 0) {
            return -EAGAIN;
        }
    }
}

int zepl_os_port_msgq_put_from_isr(zepl_os_msgq_t* queue, const void* data) {
    zepl_os_irq_key_t key;

    if ((queue == NULL) || (data == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }

    key = zepl_os_irq_lock();
    if (queue->used >= queue->max_msgs) {
        zepl_os_irq_unlock(key);
        return -ENOMSG;
    }
    zepl_os_notify_write(queue, data);
    zepl_os_irq_unlock(key);
    zepl_os_sem_give_from_isr(&queue->items);
    zepl_os_sem_give_from_isr(&queue->notify);
    return 0;
}

int zepl_os_port_msgq_get(zepl_os_msgq_t* queue, void* data, zepl_os_timeout_t timeout) {
    int rc;

    if ((queue == NULL) || (data == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }

    rc = zepl_os_sem_take(&queue->items, timeout);
    if (rc != 0) {
        if (ZEPL_OS_TIMEOUT_EQ(timeout, ZEPL_OS_NO_WAIT)) {
            return -ENOMSG;
        }
        return -EAGAIN;
    }

    {
        zepl_os_irq_key_t key = zepl_os_irq_lock();

        if (queue->used == 0u) {
            zepl_os_irq_unlock(key);
            return -EAGAIN;
        }
        zepl_os_notify_read(queue, data);
        zepl_os_irq_unlock(key);
    }
    zepl_os_sem_give(&queue->space);
    return 0;
}

int zepl_os_port_msgq_purge(zepl_os_msgq_t* queue) {
    zepl_os_irq_key_t key;

    if ((queue == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    key = zepl_os_irq_lock();
    queue->head = 0u;
    queue->tail = 0u;
    queue->used = 0u;
    zepl_os_irq_unlock(key);
    zepl_os_sem_reset(&queue->items);
    zepl_os_sem_reset(&queue->notify);
    zepl_os_sem_reset(&queue->space);
    return 0;
}

uint32_t zepl_os_port_msgq_num_used_get(zepl_os_msgq_t* queue) {
    if ((queue == NULL) || (queue->state == 0u)) {
        return 0u;
    }
    return queue->used;
}

int zepl_os_port_msgq_get_attrs(zepl_os_msgq_t* queue, zepl_os_msgq_attrs_t* attrs) {
    if ((queue == NULL) || (attrs == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }
    attrs->msg_size = queue->msg_size;
    attrs->max_msgs = queue->max_msgs;
    attrs->used_msgs = queue->used;
    return 0;
}

int zepl_os_port_msgq_wait_data(zepl_os_msgq_t* queue, zepl_os_timeout_t timeout) {
    int               rc;
    uint32_t          used;
    zepl_os_irq_key_t key;

    if ((queue == NULL) || (queue->state == 0u)) {
        return -EINVAL;
    }

    key = zepl_os_irq_lock();
    used = queue->used;
    zepl_os_irq_unlock(key);
    if (used > 0u) {
        (void) zepl_os_sem_take(&queue->notify, ZEPL_OS_NO_WAIT);
        return 0;
    }

    rc = zepl_os_sem_take(&queue->notify, timeout);
    if (rc != 0) {
        return -EAGAIN;
    }

    key = zepl_os_irq_lock();
    used = queue->used;
    zepl_os_irq_unlock(key);
    if (used == 0u) {
        return -EAGAIN;
    }
    return 0;
}
