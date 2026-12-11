/**
 * @file zepl_test.h
 * @brief 测试框架兼容入口
 *
 * 在 Zephyr 上只转包含现有测试头。FreeRTOS 薄片只提供能编译一致性用例的最小断言。
 * @author zeh
 * @version 1.1
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.1     zeh    FreeRTOS 最小断言
 * 2026-12-06 1.0     zeh    Zephyr 测试入口
 */

#ifndef ZEPL_TEST_H
#define ZEPL_TEST_H

#if defined(ZEPL_OS_PORT_FREERTOS)

void zepl_ztest_register(const char* name, void (*fn)(void));
void zepl_ztest_fail(const char* file, int line, const char* expr);

#define ZTEST(suite, fn)                                                                                               \
    static void fn(void);                                                                                              \
    static void zepl_ztest_reg_##fn(void) __attribute__((constructor));                                                \
    static void zepl_ztest_reg_##fn(void) {                                                                            \
        zepl_ztest_register(#suite "." #fn, fn);                                                                       \
    }                                                                                                                  \
    static void fn(void)

#define ZTEST_SUITE(...)

#define zassert_ok(expr, ...)                                                                                          \
    do {                                                                                                               \
        if ((expr) != 0) {                                                                                             \
            zepl_ztest_fail(__FILE__, __LINE__, #expr);                                                                \
        }                                                                                                              \
    } while (0)

#define zassert_equal(a, b, ...)                                                                                       \
    do {                                                                                                               \
        if ((long long) (a) != (long long) (b)) {                                                                      \
            zepl_ztest_fail(__FILE__, __LINE__, #a " == " #b);                                                         \
        }                                                                                                              \
    } while (0)

#define zassert_true(expr, ...)                                                                                        \
    do {                                                                                                               \
        if (!(expr)) {                                                                                                 \
            zepl_ztest_fail(__FILE__, __LINE__, #expr);                                                                \
        }                                                                                                              \
    } while (0)

#define zassert_false(expr, ...)                                                                                       \
    do {                                                                                                               \
        if (expr) {                                                                                                    \
            zepl_ztest_fail(__FILE__, __LINE__, #expr);                                                                \
        }                                                                                                              \
    } while (0)

#define zassert_not_null(expr, ...)                                                                                    \
    do {                                                                                                               \
        if ((expr) == 0) {                                                                                             \
            zepl_ztest_fail(__FILE__, __LINE__, #expr);                                                                \
        }                                                                                                              \
    } while (0)

#else

#include <zephyr/ztest.h>

#endif

#endif /* ZEPL_TEST_H */
