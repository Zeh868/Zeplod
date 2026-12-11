/**
 * @file zepl_os_util.h
 * @brief 小工具与小端读写
 * @author zeh
 * @version 1.0
 * @date 2026-12-06
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-06 1.0     zeh    工具宏与小端读写
 */

#ifndef ZEPL_OS_UTIL_H
#define ZEPL_OS_UTIL_H

#include "zepl_os_types.h"

/** 显式标记未使用的参数。 */
#define ZEPL_ARG_UNUSED(x)                  ZEPL_OS_PORT_ARG_UNUSED(x)
/** 数组元素个数。 */
#define ZEPL_ARRAY_SIZE(a)                  ZEPL_OS_PORT_ARRAY_SIZE(a)
/** 由成员指针还原外层结构体指针。 */
#define ZEPL_CONTAINER_OF(ptr, type, field) ZEPL_OS_PORT_CONTAINER_OF(ptr, type, field)
/** 取较小值。 */
#define ZEPL_MIN(a, b)                      ZEPL_OS_PORT_MIN(a, b)
/** 取较大值。 */
#define ZEPL_MAX(a, b)                      ZEPL_OS_PORT_MAX(a, b)
/** 第 n 位的掩码，n 从 0 起。 */
#define ZEPL_BIT(n)                         ZEPL_OS_PORT_BIT(n)
/** 原子对象的静态初值。 */
#define ZEPL_OS_ATOMIC_INIT(v)              ZEPL_OS_PORT_ATOMIC_INIT(v)

/**
 * @brief 从小端字节序读取 16 位
 *
 * @param src 至少 2 字节，不可为 NULL
 * @return 主机序数值
 */
static inline uint16_t zepl_os_get_le16(const uint8_t* src) {
    return zepl_os_port_get_le16(src);
}

/**
 * @brief 从小端字节序读取 32 位
 *
 * @param src 至少 4 字节，不可为 NULL
 * @return 主机序数值
 */
static inline uint32_t zepl_os_get_le32(const uint8_t* src) {
    return zepl_os_port_get_le32(src);
}

/**
 * @brief 按小端字节序写入 16 位
 *
 * @param dst 至少 2 字节，不可为 NULL
 * @param value 主机序数值
 */
static inline void zepl_os_put_le16(uint8_t* dst, uint16_t value) {
    zepl_os_port_put_le16(dst, value);
}

/**
 * @brief 按小端字节序写入 32 位
 *
 * @param dst 至少 4 字节，不可为 NULL
 * @param value 主机序数值
 */
static inline void zepl_os_put_le32(uint8_t* dst, uint32_t value) {
    zepl_os_port_put_le32(dst, value);
}

#endif /* ZEPL_OS_UTIL_H */
