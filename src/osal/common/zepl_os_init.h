/**
 * @file zepl_os_init.h
 * @brief 按优先级登记的初始化表
 *
 * 登记发生在进入 `main` 之前。`zepl_os_init_run` 按优先级从小到大调用。
 * @author zeh
 * @version 1.0
 * @date 2026-12-11
 *
 * @par 修改日志:
 *
 * Date       Version Author Description
 * 2026-12-11 1.0     zeh    初始化表
 */

#ifndef ZEPL_OS_INIT_H
#define ZEPL_OS_INIT_H

/** 登记一个启动函数。表满时忽略本次登记。 */
void zepl_os_init_register(int (*fn)(void), int prio);

/** 执行已登记的启动函数。没有登记项时直接返回。 */
void zepl_os_init_run(void);

#endif /* ZEPL_OS_INIT_H */
