/**
 * @file zepl_os_slab.c
 * @brief 公共固定块池
 *
 * 首次分配时才创建信号量，因此静态实例可以在内核启动前完成定义。
 * 空池不等待返回内存不足，等待后仍没有块返回暂时不可得。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    懒初始化块池
 */

#include <zeplod/zepl_os/zepl_os.h>

#include <stdint.h>

/**
 * @brief 建立空闲链表并创建可用计数。
 */
static int zepl_os_slab_boot(zepl_os_slab_t* slab) {
    uint32_t index;
    int      rc;

    if (slab->state != 0u) {
        return 0;
    }
    if ((slab->storage == NULL) || (slab->stride < sizeof(uint32_t)) || (slab->block_count == 0u)) {
        return -EINVAL;
    }

    for (index = 0u; index < slab->block_count; index++) {
        uint32_t* slot = (uint32_t*) (slab->storage + ((size_t) index * (size_t) slab->stride));

        *slot = index + 1u;
    }
    *(uint32_t*) (slab->storage + ((size_t) (slab->block_count - 1u) * (size_t) slab->stride)) = 0xffffffffu;
    slab->free_head = 0u;
    slab->used = 0u;

    rc = zepl_os_sem_init(&slab->avail, slab->block_count, slab->block_count);
    if (rc != 0) {
        return rc;
    }
    slab->state = 1u;
    return 0;
}

int zepl_os_port_slab_alloc(zepl_os_slab_t* slab, void** block, zepl_os_timeout_t timeout) {
    int               rc;
    zepl_os_irq_key_t key;
    uint32_t          index;
    uint8_t*          mem;

    if ((slab == NULL) || (block == NULL)) {
        return -EINVAL;
    }
    if (zepl_os_is_in_isr() && !ZEPL_OS_TIMEOUT_EQ(timeout, ZEPL_OS_NO_WAIT)) {
        return -EINVAL;
    }

    rc = zepl_os_slab_boot(slab);
    if (rc != 0) {
        return rc;
    }

    rc = zepl_os_sem_take(&slab->avail, timeout);
    if (rc != 0) {
        if (ZEPL_OS_TIMEOUT_EQ(timeout, ZEPL_OS_NO_WAIT)) {
            return -ENOMEM;
        }
        return -EAGAIN;
    }

    key = zepl_os_irq_lock();
    index = slab->free_head;
    if (index >= slab->block_count) {
        zepl_os_irq_unlock(key);
        zepl_os_sem_give(&slab->avail);
        return -ENOMEM;
    }
    mem = slab->storage + ((size_t) index * (size_t) slab->stride);
    slab->free_head = *(uint32_t*) mem;
    slab->used++;
    zepl_os_irq_unlock(key);

    *block = mem;
    return 0;
}

void zepl_os_port_slab_free(zepl_os_slab_t* slab, void* block) {
    size_t            offset;
    uint32_t          index;
    zepl_os_irq_key_t key;

    if ((slab == NULL) || (block == NULL)) {
        return;
    }
    if (zepl_os_slab_boot(slab) != 0) {
        return;
    }

    offset = (size_t) ((uint8_t*) block - slab->storage);
    if ((offset % slab->stride) != 0u) {
        return;
    }
    index = (uint32_t) (offset / slab->stride);
    if (index >= slab->block_count) {
        return;
    }

    key = zepl_os_irq_lock();
    *(uint32_t*) block = slab->free_head;
    slab->free_head = index;
    if (slab->used > 0u) {
        slab->used--;
    }
    zepl_os_irq_unlock(key);
    zepl_os_sem_give(&slab->avail);
}

uint32_t zepl_os_port_slab_num_used_get(zepl_os_slab_t* slab) {
    if (slab == NULL) {
        return 0u;
    }
    return slab->used;
}

uint32_t zepl_os_port_slab_num_free_get(zepl_os_slab_t* slab) {
    if (slab == NULL) {
        return 0u;
    }
    return slab->block_count - slab->used;
}
