/**
 * @file zepl_os_freertos_main.c
 * @brief FreeRTOS 一致性测试入口
 *
 * 测试任务位于业务优先级顶端。失败时进程以非零状态退出。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    测试任务与最小运行器
 */

#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <stdlib.h>

#include "zepl_os_init.h"

/** 单次进程可登记的用例上限。 */
#define ZEPL_ZTEST_CAP           64

/** 测试任务栈，单位是 StackType_t。POSIX 上真正的 C 栈是 pthread 栈。 */
#define ZEPL_FR_TEST_STACK_WORDS 512

struct zepl_ztest_item {
    const char* name;
    void (*fn)(void);
};

static struct zepl_ztest_item g_zepl_ztests[ZEPL_ZTEST_CAP];
static int                    g_zepl_ztest_count;
static int                    g_zepl_ztest_failed;
static const char*            g_zepl_ztest_current;

static StackType_t  g_zepl_test_stack[ZEPL_FR_TEST_STACK_WORDS];
static StaticTask_t g_zepl_test_tcb;

void zepl_ztest_register(const char* name, void (*fn)(void)) {
    if ((name == NULL) || (fn == NULL) || (g_zepl_ztest_count >= ZEPL_ZTEST_CAP)) {
        return;
    }
    g_zepl_ztests[g_zepl_ztest_count].name = name;
    g_zepl_ztests[g_zepl_ztest_count].fn = fn;
    g_zepl_ztest_count++;
}

void zepl_ztest_fail(const char* file, int line, const char* expr) {
    fprintf(stderr, "FAIL %s %s:%d %s\n", (g_zepl_ztest_current != NULL) ? g_zepl_ztest_current : "?", file, line,
            (expr != NULL) ? expr : "");
    fflush(stderr);
    g_zepl_ztest_failed++;
}

/**
 * @brief 依次运行已登记用例。
 *
 * @return 全部通过时为 0，否则为 1
 */
static int zepl_ztest_run_all(void) {
    int index;
    int failed_tests = 0;

    for (index = 0; index < g_zepl_ztest_count; index++) {
        int before = g_zepl_ztest_failed;

        g_zepl_ztest_current = g_zepl_ztests[index].name;
        printf("RUN %s\n", g_zepl_ztest_current);
        fflush(stdout);
        g_zepl_ztests[index].fn();
        if (g_zepl_ztest_failed != before) {
            printf("FAIL %s\n", g_zepl_ztest_current);
            failed_tests++;
        } else {
            printf("PASS %s\n", g_zepl_ztest_current);
        }
        fflush(stdout);
    }
    printf("%d tests, %d failed\n", g_zepl_ztest_count, failed_tests);
    fflush(stdout);
    return (failed_tests == 0) ? 0 : 1;
}

/**
 * @brief 在调度器内运行测试并结束进程。
 */
static void zepl_fr_test_task(void* arg) {
    int rc;

    (void) arg;
    zepl_os_init_run();
    rc = zepl_ztest_run_all();
    fflush(stdout);
    fflush(stderr);
    exit(rc);
}

int main(void) {
    TaskHandle_t task;

    task = xTaskCreateStatic(zepl_fr_test_task, "test", ZEPL_FR_TEST_STACK_WORDS, NULL,
                             (UBaseType_t) (configTIMER_TASK_PRIORITY - 1), g_zepl_test_stack, &g_zepl_test_tcb);
    if (task == NULL) {
        fprintf(stderr, "test task create failed\n");
        return 1;
    }
    vTaskStartScheduler();
    fprintf(stderr, "scheduler returned\n");
    return 1;
}
