/**
 * @file zepl_os_mem.h
 * @brief 固定块池与可变长堆
 *
 * 块池分配在中断里只能不等待。可变长分配禁止在中断里使用。
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    内存接口
 */

#ifndef ZEPL_OS_MEM_H
#define ZEPL_OS_MEM_H

#include "zepl_os_types.h"

/** 静态定义固定块池。对齐按字节计。 */
#define ZEPL_OS_SLAB_DEFINE(name, block_size, count, align) ZEPL_OS_PORT_SLAB_DEFINE(name, block_size, count, align)

/**
 * @brief 分配一块固定内存
 *
 * 中断上下文必须传入不等待。
 *
 * @param slab 块池，不可为 NULL
 * @param block 输出块指针的地址，不可为 NULL
 * @param timeout 没有空闲块时的等待上限
 * @return 成功；没有空闲块；等待后仍没有；中断里使用了会等待的超时
 */
static inline int zepl_os_slab_alloc(zepl_os_slab_t* slab, void** block, zepl_os_timeout_t timeout) {
    return zepl_os_port_slab_alloc(slab, block, timeout);
}

/**
 * @brief 归还固定块
 *
 * @param slab 块池，不可为 NULL
 * @param block 先前分配的块，不可为 NULL
 */
static inline void zepl_os_slab_free(zepl_os_slab_t* slab, void* block) {
    zepl_os_port_slab_free(slab, block);
}

/**
 * @brief 已分配块数
 *
 * @param slab 块池，不可为 NULL
 * @return 已分配数量
 */
static inline uint32_t zepl_os_slab_num_used_get(zepl_os_slab_t* slab) {
    return zepl_os_port_slab_num_used_get(slab);
}

/**
 * @brief 空闲块数
 *
 * @param slab 块池，不可为 NULL
 * @return 空闲数量
 */
static inline uint32_t zepl_os_slab_num_free_get(zepl_os_slab_t* slab) {
    return zepl_os_port_slab_num_free_get(slab);
}

/**
 * @brief 分配可变长内存。禁止在中断里调用。
 *
 * @param size 字节数
 * @return 内存地址；失败返回 NULL
 */
static inline void* zepl_os_heap_alloc(size_t size) {
    return zepl_os_port_heap_alloc(size);
}

/**
 * @brief 释放可变长内存。`ptr` 可为 NULL。
 *
 * @param ptr 先前分配的地址
 */
static inline void zepl_os_heap_free(void* ptr) {
    zepl_os_port_heap_free(ptr);
}

#endif /* ZEPL_OS_MEM_H */
