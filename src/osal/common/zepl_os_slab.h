/**
 * @file zepl_os_slab.h
 * @brief 公共固定块池类型
 *
 * 调用方必须已经定义 `zepl_os_sem_t` 与 `zepl_os_timeout_t`。本头不包含平台头。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    公共块池类型与静态实例宏
 */

#ifndef ZEPL_OS_SLAB_H
#define ZEPL_OS_SLAB_H

#include <stddef.h>
#include <stdint.h>

/** 单块步长，至少能放下空闲链表下标。 */
#define ZEPL_OS_SLAB_STRIDE(block_size, align)                                                                         \
    (((((block_size) < sizeof(uint32_t)) ? sizeof(uint32_t) : (block_size)) + ((align) - 1u)) / (align) * (align))

typedef struct zepl_os_slab {
    uint8_t       state;
    uint32_t      stride;
    uint32_t      block_count;
    uint32_t      used;
    uint32_t      free_head;
    uint8_t*      storage;
    zepl_os_sem_t avail;
} zepl_os_slab_t;

/**
 * @brief 静态块池。首次分配时才建立空闲链表，避免在内核尚未启动时创建信号量。
 */
#define ZEPL_OS_SLAB_INSTANCE(name, block_size, count, align)                                                          \
    static uint8_t name##_mem[((count) * ZEPL_OS_SLAB_STRIDE((block_size), (align)))] __attribute__((aligned(align))); \
    zepl_os_slab_t name = {                                                                                            \
        .stride = (uint32_t) ZEPL_OS_SLAB_STRIDE((block_size), (align)),                                               \
        .block_count = (uint32_t) (count),                                                                             \
        .storage = name##_mem,                                                                                         \
    }

int      zepl_os_port_slab_alloc(zepl_os_slab_t* slab, void** block, zepl_os_timeout_t timeout);
void     zepl_os_port_slab_free(zepl_os_slab_t* slab, void* block);
uint32_t zepl_os_port_slab_num_used_get(zepl_os_slab_t* slab);
uint32_t zepl_os_port_slab_num_free_get(zepl_os_slab_t* slab);

#endif /* ZEPL_OS_SLAB_H */
