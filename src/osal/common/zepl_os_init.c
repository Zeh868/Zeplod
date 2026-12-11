/**
 * @file zepl_os_init.c
 * @brief 固定容量的启动函数表
 *
 * 构造函数只登记，真正调用发生在调度器已经运行之后。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    启动函数表
 */

#include "zepl_os_init.h"

#include <stddef.h>

/** 启动项上限。超出后新的登记被忽略。 */
#define ZEPL_OS_INIT_CAP 64

struct zepl_os_init_item {
    int (*fn)(void);
    int prio;
};

static struct zepl_os_init_item g_zepl_os_init_items[ZEPL_OS_INIT_CAP];
static int                      g_zepl_os_init_count;

void zepl_os_init_register(int (*fn)(void), int prio) {
    if ((fn == NULL) || (g_zepl_os_init_count >= ZEPL_OS_INIT_CAP)) {
        return;
    }
    g_zepl_os_init_items[g_zepl_os_init_count].fn = fn;
    g_zepl_os_init_items[g_zepl_os_init_count].prio = prio;
    g_zepl_os_init_count++;
}

void zepl_os_init_run(void) {
    int index;
    int cursor;

    for (index = 1; index < g_zepl_os_init_count; index++) {
        struct zepl_os_init_item key = g_zepl_os_init_items[index];

        cursor = index - 1;
        while ((cursor >= 0) && (g_zepl_os_init_items[cursor].prio > key.prio)) {
            g_zepl_os_init_items[cursor + 1] = g_zepl_os_init_items[cursor];
            cursor--;
        }
        g_zepl_os_init_items[cursor + 1] = key;
    }

    for (index = 0; index < g_zepl_os_init_count; index++) {
        int rc = g_zepl_os_init_items[index].fn();

        if (rc != 0) {
            continue;
        }
    }
}
