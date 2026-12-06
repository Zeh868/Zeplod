> 语言: **中文** | [English](../../en/20-architecture/28-osal-cross-platform-design.md)

> 受控发布：冻结基准 v3.6，源稿 sha256 前 12 位 `42976a6dad7d`。该哈希标识冻结时的草稿。2026-12-06 Owner 施工修订已写入本受控副本：G2 的 ARM 对比板改为 `nucleo_f767zi`；并按 OSAL-013 补入 64+5 接口清单与 11 步移植指南初稿。不改应用默认配置，不改 CI。

# OSAL 跨 RTOS 适配设计（v3.6）

> 状态：**已冻结基准 v3.6（通过独立架构复审及条件核验；范围落定为 FreeRTOS + RT-Thread，ThreadX 暂缓）**。内部独立前置评审共 3 轮，第 3 轮为「有条件通过」；外部评审发现 3C/5M/2m 修订为 v3.5；独立复审发现 3C/3M/3m 修订为 v3.6，经差异复审给出「有条件通过」并按两条解除条件补全后确认冻结，可交接施工。
> 取代 `2026-05-22-OSAL-cross-platform-design.md`（v2.0，未实施）；差异见 §10。
> 证据基线：分支 `feature/osal`，基于 main@c033b72；行号均指当前源码（2026-12-06 只读盘点）。
> RTOS 事实的核实口径见 §3.3；标「未核实」的条目不作为设计依据。

## 0. 摘要

本设计要让 Zeplod 的框架代码不再直接依赖 Zephyr，为多 RTOS 适配提供稳定接缝。按 Owner 确认后的路线图，本次实施优先覆盖 **FreeRTOS** 与 **RT-Thread**，**ThreadX（及 CMSIS-RTX5、NuttX）暂缓不排期**。结论有四点。

1. 内核耦合面很窄。`src/` 与 `include/` 共 136 个 C/H 文件、约 3.9 万行，实际用到的 `k_*` 函数约 47 种、内核对象 9 类。大头在别处：配置（`CONFIG_*` 1112 处、`IS_ENABLED` 229 处）、日志（`LOG_*` 698 处）、原子操作（约 480 处）和测试框架（41 个测试文件全部依赖 ztest）。
2. 现有代码的可移植性基础比预期好。线程生命周期已经是「有界 join、失败不 abort、协作退出」，定时器到期回调已按非阻塞约束编写，三个业务后端接口已是 RTOS 中立。但同时存在 3 处持锁直接 `memset` 摧毁/重建互斥锁（及 `sys_timer` 重复 `init`）和定时器回调上下文差异问题，需在 OSAL 契约与 S3 迁移中一并闭环。
3. 推荐方案是「统一 API `zepl_os_*` + 每个 RTOS 一个 port」。Zephyr port 用类型别名加 inline 直通实现，不新增调用开销，公共头在 Zephyr 上的 ABI 与源码兼容性不变。
4. 分阶段推进：S0 护栏与基线、S1 OSAL 与 Zephyr port、S2 FreeRTOS OSAL 薄片验证、S3 框架迁移、S4 框架跑上 FreeRTOS、S5a RT-Thread 全框架接入与 G3 复验；S5b（CMSIS-RTX5、NuttX、ThreadX 暂缓）与 S6（平台服务对齐）按需触发。S0–S4 及 S5a 为本次路线图必做范围，抽象先在 FreeRTOS 上实测验证（S2），再大规模迁移（S3）。

Owner 决策项见 §8：其中路线图（FreeRTOS S2/S4 → RT-Thread S5a、ThreadX 暂缓）及 D2–D16 已按本次确认口径落定，D8 的 `.github/workflows/ci.yml` 实质改动仍须在修改 CI 前另行核准。

## 1. 目标、非目标与约束

### 1.1 目标

下述五条目标都可追溯到 §7 的验收条件。

- G1 RTOS 中立：§4.1 定义的「中立集」内不出现 `#include <zephyr/...>`，也不直接调用内核或子系统 API，由脚本门禁保证。
- G2 Zephyr 零回归：默认应用与测试矩阵的行为不变；公共头在 Zephyr 上的 ABI 与源码兼容性不变；Zephyr 路径不新增函数调用开销。
- G3 可增量移植：新增一个 RTOS 只需四类东西——port 目录、构建入口与配置、启动初始化胶水、板级服务后端（按需），不改框架代码。
- G4 可验证：每个 port 用同一套 OSAL 一致性测试和同一套框架测试验证。
- G5 不扩大接口面：OSAL 只覆盖框架实际用到的原语，以 §2.2 清单为准，不预留未使用的能力。

### 1.2 显式非目标

**表 0　非目标**

| 编号 | 非目标 | 说明 |
| --- | --- | --- |
| N1 | Linux/POSIX 原生 port | 延续 v2.0：Linux 侧归 Lixlod，PC 调试继续用 native_sim。已确认，见 D9 |
| N2 | 统一外设、驱动、设备树抽象 | GPIO、UART、Flash、看门狗走平台胶水，不进 OSAL |
| N3 | 为 Zephyr 专有子系统做跨 RTOS 等价实现 | settings/NVS、mcumgr、net_mgmt、Zephyr shell 本身只定义后端缝，实现按需 |
| N4 | 修改公共 API 的语义或行为 | 含线程生命周期契约与事件系统契约 |
| N5 | 升级 Zephyr、改 west/Kconfig 主流程、改现有 CI 板型 | 新增 CI 作业需另行授权，见 D8 |
| N6 | 在 S1–S4 期间重构框架内部逻辑 | 先机械替换后语义调整，不顺手优化 |
| N7 | 把 RTOS 内核源码并入本仓库 | 各 port 通过外部路径引入内核，避免许可证混合与仓库膨胀 |

### 1.3 约束

- C1 遵守 `AGENTS.md` 第 4–8 节：C11 与命名规范、中文 Doxygen、include 顺序、锁层级、事件系统强约束、`APP_INIT_PRIO_*` 与 `APP_VERSION` 的单一来源。
- C2 已发布契约：`APP_VERSION` 为 1.0.0，公共头的类型变更必须保证 Zephyr 上的源码兼容。
- C3 CI 主路径仍是 Zephyr 4.3.0 + native_sim。qemu_riscv32 只用于 Windows 本地，不在 CI 内（D14）。
- C4 覆盖率门禁按路径计算（`src/core` 不低于 80% 等），S1–S4 不移动现有文件，拆分只新增文件。
- C5 各 RTOS 内核许可证均为宽松许可（表 4），port 代码只 include 内核头文件，不引入额外许可证义务。
- C6 `docs/superpowers/` 被 `.gitignore:61` 忽略，设计稿属于本地草稿，不受版本控制；冻结后的基线须发布到受控的 canonical 文档（OSAL-003）。

### 1.4 车道判定

本设计同时属于新模块、跨模块重构与架构变更，按标准车道推进：5 项论证 → 独立前置评审 → Owner 冻结 → 排 PANEL → 新会话施工 → 波次审查 → 收尾。本次会话只完成到「独立前置评审」，不改任何 C/H 文件。

## 2. 现状证据

### 2.1 耦合面量化

表 1 给出 `src/` 与 `include/` 的依赖统计。计数为标识符出现次数，含声明与注释。

**表 1　Zephyr 依赖量化基线（src + include，136 个 C/H，约 3.89 万行）**

| 类别 | 指标 | 数量 |
| --- | --- | --- |
| 头文件 | 含 `#include <zephyr/...>` 的文件 | 90 / 136 |
|  | `logging/log.h`、`kernel.h`、`init.h`、`sys/util.h`、`sys/atomic.h` | 67、50、24、21、15 个文件 |
| 内核调用 | `k_*` 函数种类 | 约 47 种 |
|  | 出现最多的 6 个 | `k_mutex_unlock` 177、`k_mutex_lock` 103、`k_spin_unlock` 71、`k_spin_lock` 47、`k_uptime_get_32` 44、`k_malloc` 38 |
|  | 宏 | `K_FOREVER` 122、`K_NO_WAIT` 50、`K_MSEC` 40、`K_MEM_SLAB_DEFINE` 15、`K_KERNEL_STACK_MEMBER` 9、`K_THREAD_STACK_SIZEOF` 10、`K_MUTEX_DEFINE` 7 |
| 工具宏 | `ARG_UNUSED` | 229 处，44 个文件（公共头 40 处） |
|  | `ARRAY_SIZE`、`CONTAINER_OF`、`MIN`、`MAX`、`BIT`、`__aligned`、`__noinit`、`ATOMIC_INIT` | 10、2、11、2、2、5、1、10 处 |
|  | `sys_get_le16` 等字节序函数、`printk` | 7 处；19 处，分布在 3 个文件 |
| shell | `shell_print`、`shell_error`、`SHELL_CMD`、`SHELL_STATIC*`、`SHELL_SUBCMD*` | 110、18、31、9、9 处，全部在 7 个文件内 |
| 原子操作 | `atomic_*` 调用 | 约 480 处（`atomic_get` 214、`atomic_set` 166、`atomic_inc` 49、`atomic_dec` 22、`atomic_cas` 15 等） |
| 配置 | `CONFIG_*` | 1112 处，206 个符号 |
|  | `IS_ENABLED(` | 229 处 |
| 日志 | `LOG_INF`、`LOG_WRN`、`LOG_ERR`、`LOG_DBG` | 620 处（中立集去注释实测，含 `LOG_MODULE_*`/`LOG_LEVEL_WRN` 共 698 处；`SYS_LOG_HEXDUMP_*` 2 处为 `include/zeplod/sys_log.h:183,185` 自有宏） |
|  | `LOG_MODULE_REGISTER`、`LOG_MODULE_DECLARE` | 59 处、18 处（中立集去注释实测；原文含注释为 47/18） |
| 初始化 | `SYS_INIT(` | 29 处（去注释实测） |
| 断言 | `BUILD_ASSERT`、`__ASSERT`、`__ASSERT_NO_MSG` | 24、4、3（去注释实测） |
| 公共头 | `include/zeplod/` 中 include `<zephyr/...>` | 14 个头文件，19 处 |
|  | 公共头按值内嵌的 Zephyr 类型 | `struct k_mutex` 6、`struct k_thread` 5、`struct k_msgq` 3、`struct k_sem` 2、`atomic_t` 9（另有指针成员 `struct k_thread*` 3 处） |
|  | 公共签名中的 Zephyr 类型 | `k_timeout_t` 4 处；返回值 `struct k_msgq*` 1 处；`k_tid_t` 参数 3 处（`sys_watchdog.h:154,161,168`） |

`tests/` 是另一个耦合重灾区：41 个源文件、约 1.57 万行，全部 include `<zephyr/...>`；`ZTEST` 502 处、`ZTEST_SUITE` 42 处、`zassert_*` 约 2970 处；直接使用内核 API 与超时宏约 440 处（其中 `k_*` 调用 228 处），`atomic_*` 约 340 处。

### 2.2 内核语义依赖清单

以下十条是 OSAL 必须原样承载的语义，每条给出代码锚点。

1. **线程**。共 12 处 `k_thread_create`，options 均为 0。创建时显式提供栈，Zephyr 的两种栈类型并存：`K_KERNEL_STACK_MEMBER` 9 处（含 `ipc_service_t` 的两个栈，`include/zeplod/ipc_service.h:209,211`），`K_THREAD_STACK_DEFINE` 4 处、`K_THREAD_STACK_SIZEOF` 10 处；其中 `src/services/sys_watchdog.c:112,309` 交叉混用了 `K_KERNEL_STACK_MEMBER` 与 `K_THREAD_STACK_SIZEOF`，S3 2d 波须修正为 `ZEPL_OS_KSTACK_SIZEOF`。7 处为挂起创建（`K_FOREVER`，其中 4 处在示例模块），之后 `k_thread_start`（如 `src/core/event_dispatcher.c:493-511`）；5 处立即运行（`src/data_bus/data_bus.c:172-174`、`src/modules/ipc_service/ipc_service_lifecycle.c:168-185` 等）。join 带超时，默认 500 ms（`include/zeplod/zepl_thread_service.h:20`）；超时后保持「已启动」状态以便重试 join，不 abort（`event_dispatcher.c:522-536`、`ipc_service_lifecycle.c:280-293`）。在服务线程内调用 stop 以 `k_current_get()` 比较判定并返回 `-EDEADLK`（`ipc_service_lifecycle.c:250-253`）；`lock_order`、`event_sticky`、`ipc_service`、`sys_watchdog` 也会把 `k_current_get()` 用于 `main` 或外部创建线程的标识。`k_thread_abort` 在 `src/` 中零调用，4 处命中均为注释，注释口径是「join 超时不得 abort，线程频繁持锁」（`src/services/sys_watchdog.c:350`）。
2. **互斥锁**。依赖优先级继承与带超时的获取；未发现递归加锁依赖。共有 3 处依赖「BSS 零初始化的 `k_mutex` 可直接加锁」这一 Zephyr 特有行为：`src/services/sys_memory.c:653-654`、`src/services/sys_watchdog.c:216` 与 `src/services/sys_log.c:322`。且这 3 处重复初始化逻辑均在**持锁未 unlock** 下直接 `memset(&g_*, 0, ...)` 摧毁互斥锁再重新 `k_mutex_init`；全仓另有至少 7 处模块/服务在重复 `init`、销毁或槽位复用时对已初始化内核对象执行 `memset` 或重复 `init` 而未 `deinit`（`ipc_service_lifecycle.c:93-125`、`ipc_pending_table.c:57`、`event_dispatcher.c:359,421,609-641`、`event_system_lifecycle.c:166,174,426-494`、`event_queue.c:540,1061-1105`、`data_bus.c:158,162,190-280`、`module_manager_lifecycle.c:31-32,223-293`、`sys_timer.c:204-205,227,254,346-347`、`sys_watchdog.c:111,233,253`）：在 FreeRTOS 上持锁不解锁会破坏任务 TCB `uxMutexesHeld` 与优先级继承状态，在 RT-Thread 上未 `detach` 即 `memset`/二次 `init` 会直接破坏全局 `rt_object_container` 链表。`K_MUTEX_DEFINE` 7 处。
3. **自旋锁与关中断**。`src/core` 的 3 把 `k_spinlock` 均不与 ISR 共享，ISR 调用被拒绝（`src/core/event_memory.c:475`、`event_sticky.c:250`、`lock_order.c:186`）；数据总线的 `g_ready.lock` 与通道锁被 ISR 发布路径与线程共用（`src/data_bus/data_bus_ready.c:98-106` 的 `data_bus_ready_signal`、`data_bus_channel.c:464`）。`irq_lock` 仅 1 处（`event_memory.c:94`）。`zepl_lock_enter` 与 `zepl_lock_exit` 的实现依赖 `k_spinlock` 与 `k_is_in_isr`（`src/core/lock_order.c:165-330`）。
4. **信号量**。计数与二值两种，使用 `K_SEM_MAX_LIMIT` 与 `k_sem_reset`。IPC 的 give 全部在线程上下文（`src/modules/ipc_service/ipc_service_call.c:110,444-450`、`ipc_service_dispatcher.c:119`）。数据总线的 ISR 发布路径经 `data_bus_ready_signal`（`src/data_bus/data_bus_ready.c:129`）取自旋锁并调用 `k_sem_give(&g_dispatcher_sem)` 通知分发线程，该函数被线程与 ISR 共用；同一路径还会打日志（`data_bus_channel.c:649`）。
5. **消息队列**。静态缓冲（`include/zeplod/ipc_service.h:198-206`）。线程侧 put 带超时，依赖超时返回 `-EAGAIN` 后分段重试（`src/core/event_queue.c:167-186`、`ipc_service_lifecycle.c:33-47`）；ISR 侧 put 恒为 `K_NO_WAIT`，满则丢弃并计数（`event_queue.c:569-576`）。`k_msgq_purge` 3 处（`ipc_service_lifecycle.c:338-339`、`src/services/sys_timer.c:252`）。`k_msgq_get_attrs` 用于满与容量的一致快照（`event_queue.c:367`）；`k_msgq_num_used_get` 在 ISR 安全的入队记录路径内调用（`event_queue.c:217-219`）。`k_poll` 以「等待队列非空但不取走」的方式把出队等待移出重排锁（`event_queue.c:718-748`）。
6. **内存**。`K_MEM_SLAB_DEFINE` 15 处，覆盖事件壳、事件数据、调试跟踪、总线通道与总线块（`src/core/event_memory.c:36-61,440`、`src/data_bus/data_bus_channel.c:39`、`data_bus_memory.c:31-55`）；ISR 路径的 slab 分配恒为 `K_NO_WAIT`。`k_malloc` 与 `k_free` 是线程路径的回退（`event_queue.c:125`、`data_bus_channel.c:90-91`）。`sys_memory` 是自实现的首次适应分配器，不依赖内核堆 API（`src/services/sys_memory.c:132-138`）；`ipc_shared_mem` 是自实现的固定块池，不使用 `k_mem_slab`。
7. **定时器**。`event_timer` 用静态 `k_timer` 槽池（`src/core/event_timer.c:55,636`），`sys_timer` 是每定时器一个 `k_timer`。`k_timer_init` 共 3 处，均为三参数且 `stop_fn` 为 NULL（`event_timer.c:636`、`src/services/sys_timer.c:205,346`）。到期回调只做 slab 分配、`event_publish_from_isr` 或队列投递（`sys_timer.c:774`）与原子计数（`event_timer.c:205-219`、`sys_timer.c:763-777`）；需要线程上下文的回调由服务线程执行（`sys_timer.c:861-899`）。停止时 `timer_cancel_common`（`event_timer.c:457-460`）与 `event_timer_pool_cancel_all`（`event_timer.c:652-660`）均在 `k_timer_stop` 后以 `k_busy_wait(50)` 忙等 `EVENT_TIMER_SLOT_FIRING` 退出（`event_queue_reorder_begin` 在 `event_queue.c:97-99` 也有 `k_yield()` 等待 `isr_ops_in_flight` 归零）——在定时器运行于守护线程（FreeRTOS）且单核调用线程优先级不低于定时器线程时，`busy_wait` 或纯 `yield` 会直接饿死低优先级回调线程，S3 2d 须在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` 下改为短睡眠退避（`zepl_os_thread_sleep(ZEPL_OS_MS(1))`）。另测试中 `test_data_bus.c:189-194,992`、`test_event_priority.c:82-93,588,643,702`、`test_event_sticky.c:446` 共 4 处用 `k_timer` 模拟 ISR 上下文（其中 `test_data_bus.c:193` 调 `data_bus_publish`、`test_event_priority.c:87` 调 `event_queue_enqueue`、`:643` 回调内调 `k_timer_start`）。
8. **时间**。`k_uptime_get` 与 `k_uptime_get_32`、`k_msleep` 与 `k_sleep`、时间点换算（`sys_timepoint_calc`、`sys_timepoint_timeout`、`sys_timepoint_expired`）、`k_cycle_get_64` 加 `sys_clock_hw_cycles_per_sec` 用于延迟统计（`src/core/event_dispatcher.c:1236-1248`）、`k_busy_wait` 3 处。另有 7 处 1 ms 休眠（`src/core/event_system_lifecycle.c:31,85`、`src/data_bus/data_bus.c:249`、`data_bus_consumer.c:253`、`src/modules/module_manager.c:74`、`module_manager_lifecycle.c:142,200`），依赖「非零超时至少等待 1 tick」。
9. **原子**。公共结构体字段包括 `registered`、`in_flight`、`draining`、`shutdown`、`stop_in_progress`、`ref_count`、`completed`（`include/zeplod/event_system.h:281`、`module_base.h:177-178`、`ipc_service.h:119,228-229`、`ipc_shared_mem.h:127,144`）；用到 get、set、inc、dec、add、cas、clear 与位操作 `atomic_test_and_set_bit`、`atomic_clear_bit`（`src/core/event_system_lifecycle.c:30-40`）。其中 `atomic_cas` 全仓 19 处均按值传入旧值（多为字面量 `0`/`1`）。
10. **ISR 判定与延迟工作**。`k_is_in_isr` 32 处，用于发布分流、生命周期拒绝与定时器提交门控。需注意当前 `event_publish_from_isr`（`src/core/event_system_publish.c:196,222`）仍经 `event_queue_enqueue` 内部的 `k_is_in_isr()` 二次判断；当定时器回调运行在线程上下文（FreeRTOS Timer Daemon）时，`k_is_in_isr()` 为假会误走加锁的 `event_queue_enqueue_thread()`，S3 2d 须让 `event_publish_common(..., from_isr=true)` 直调 `event_queue_enqueue_isr()`。延迟工作只出现在 `src/modules/connectivity/connectivity_module.c`：专用工作队列加 `k_work_delayable`（`:101-102,215-217,794-796,876-882`）。

线程优先级直接使用 Zephyr 的数值方向，例如分发线程默认 5、范围 1–15，Kconfig 注释写明「lower = higher」（`Kconfig:64-69`）。

### 2.3 非内核耦合

表 2 汇总内核之外的 Zephyr 依赖。

**表 2　子系统依赖与现有接缝**

| 子系统 | 使用点 | 现状判断 |
| --- | --- | --- |
| 日志 | 67 个文件直用 `LOG_*` | 硬耦合。模块级别并不统一：`CONFIG_SYS_LOG_LEVEL` 37 处、`CONFIG_DATA_BUS_LOG_LEVEL` 5 处、`CONFIG_THREAD_IPC_SERVICE_LOG_LEVEL` 2 处，`CONFIG_THREAD_IPC_SERVICE_SHARED_MEM_LOG_LEVEL`、`LOG_LEVEL_WRN` 与无级别各 1 处；另有 `LOG_MODULE_DECLARE` 18 处。`src/services/sys_log.c:19` 含未使用的 `<zephyr/logging/log_ctrl.h>` 死 include（S3 2e 移除）。`sys_log` 是独立通道（printk 直出、静态环形缓冲、可选 RTT），不是 Zephyr logging 的包装（`src/services/sys_log.c:228-284`） |
| 控制台输出 | `printk` 19 处 | `src/services/sys_memory.c` 10 处（内存转储）、`sys_log.c` 6 处、`src/app/app_main.c` 3 处（banner） |
| shell | 7 个文件注册 8 个顶级命令、约 32 个子命令 | 硬耦合。处理函数签名为 `int (*)(const struct shell *, size_t, char **)`，受 `CONFIG_SHELL` 与各 `*_SHELL` 门控 |
| 键值存储 | 仅 `src/app/app_kv.c:557-579` 的 4 个 settings 调用 | 接缝清晰，最小接口为 init、save、load 三步 |
| OTA | `src/modules/ota/ota_transport_mcuboot.c:69-164`、`ota_transport_mcumgr_smp.c:57-199`、`src/modules/ota/ota_module.c:672,678,821` | 传输后端接口 RTOS 中立，两个实现依赖 MCUboot 与 mcumgr。但模块本体 `ota_module.c` 直接调用了 `boot_write_img_confirmed`、`boot_request_upgrade` 与 `sys_reboot`，需要补平台钩子（§4.11） |
| 网络 | wifi、ethernet、cellular 三个后端 | 后端接口 RTOS 中立（`include/zeplod/connectivity_backend.h:44-77`），实现依赖 Zephyr 网络栈 |
| 看门狗 | `src/services/sys_watchdog.c:161-207,713-726` | 硬件路径已在 `#ifdef CONFIG_WATCHDOG` 内；线程识别用 `k_tid_t` 句柄加调用方自报名字 |
| 故障转储 | `src/services/sys_fault_dump.c:19,55,59` | 只用 `__noinit` 保留 RAM 与自旋锁；未实现 `k_sys_fatal_error_handler`，fault hook 本身缺失 |
| 重启 | `src/modules/ota/ota_module.c`、`src/modules/recovery/recovery_policy.c`、`src/services/sys_watchdog.c` | 中立集内 3 个文件包含 `<zephyr/sys/reboot.h>`，共 4 处 `sys_reboot` 调用，统一改走重启钩子 |
| 设备树与驱动 | `sys_watchdog.c:173-181`、`src/modules_examples/example_module_gpio.c:34-40`、`example_module_uart.c:147-180` | 仅看门狗探测与两个示例模块 |
| 配置入口 | `include/zeplod/app_config.h:22` | 唯一 include `<zephyr/autoconf.h>` 的框架头 |

三个业务后端接口（connectivity、ota_transport、remote_ops_backend）只使用 `void*` 与 `stdint` 类型，null 后端不依赖 Zephyr API。这是现成的移植缝。

### 2.4 构建、测试、CI 与文档治理

构建侧的事实决定 S4 的工作量。

- 根 `CMakeLists.txt:124` 执行 `find_package(Zephyr)`；各模块 CMakeLists 统一写 `target_sources(app PRIVATE ...)`，全仓没有 `zephyr_library_*` 与 `zephyr_linker_sources`。
- 根 `Kconfig:6` `rsource "Kconfig.zephyr"`；7 个 Kconfig 文件通过 `select`、`depends on` 等引用了 21 个 Zephyr 自带符号，如 `Kconfig:13` 的 `select POLL` 与 `Kconfig:666` 的 `select REBOOT`。
- `tests/CMakeLists.txt` 按 `CONFIG_*` 条件选源（`:64-255`），include 路径逐个硬编码（`:260-273`）。
- CI 以 Zephyr 4.3.0 为准：native_sim 跑约 17 组 CONF_FILE，带 gcovr 覆盖率门禁、asan/ubsan、twister，另有 3 块 ARM 板交叉构建。CI 不跑 qemu_riscv32，它只是 Windows 本地 `scripts/run_tests.ps1` 的默认板。
- 新增 canonical 文档必须中英成对，并登记到 `scripts/lint_docs.py:27-71` 的 `BILINGUAL_MAPPING`、文档索引与代码文档映射。

顺带发现一处与本设计无关的问题，只登记不处理：根 `CMakeLists.txt:3` 标注 `SPDX-License-Identifier: GPL-3.0`，根 `Kconfig:2` 标注 `Apache-2.0`，仓库另有 `LICENSE_COMMERCIAL.md`。许可证口径由 Owner 确认；本稿的 C5 只讨论各 RTOS 内核的许可证。

### 2.5 前置假设与验证方式

表 3 列出尚未实测的假设。S2 必须先验证 A2、A4、A5、A7、A8，S3 才能开始；A3 在 S4 的首包验证；任一假设不成立时停手修订方案，不带病进入下一阶段。

**表 3　前置假设**

| 编号 | 假设 | 当前状态 | 验证方式 |
| --- | --- | --- | --- |
| A1 | 类型别名加 inline 直通可使 Zephyr 上的公共头 ABI 与运行行为不变 | 源码推断，未实测 | S1 与 S3 每波跑全测试矩阵；每波由 CI 的 ARM 作业对比 S0 的 `--size` 与函数数量基线 |
| A2 | 「入口包装加退出信号量」能在无 join 的 RTOS 上实现带超时的 join，并满足现有契约 | 未实测 | S2 一致性测试用例；S4 再跑事件与 IPC 生命周期测试套 |
| A3 | Zeplod 的 Kconfig 去掉 Zephyr 胶水后可被 kconfiglib 独立解析，生成等价宏 | 未实测 | S4 首包的原型脚本 |
| A4 | `k_poll` 的用途可用 port 内的 peek 或内置计数信号量等价实现 | 未实测 | S2 在第二个 RTOS 上验证实际走的那条路径；内置信号量路径另在 Zephyr 上用 `src/osal/common/` 的对照实现跑同一套一致性测试 |
| A5 | 各 RTOS 的 tick 分辨率差异不影响 500 ms join、100 ms 轮询与 1 ms 休眠等契约 | 未实测，各 RTOS 默认 tick 未逐一核实 | S2 一致性测试；超时取整规则写入 §4.4 的通用约定 |
| A6 | Zephyr 4.3.0 的 `k_timer` 到期回调运行在系统时钟 ISR | 已核对官方文档：到期函数由 system clock interrupt handler 执行。检索到的是 main 分支文档，未逐字核对 4.3.0 tag | Zephyr port 直通，不受影响 |
| A7 | 7 处挂起创建在线程创建即运行的 RTOS 上可用入口包装或延迟创建等价实现，`start` 之前的行为也一致 | 未实测 | S2 一致性用例：挂起创建、设名、start、join |
| A8 | `join` 返回 0 的瞬间，被 join 线程已不再访问其栈与控制块；否则 join 后立即重建线程会损坏栈 | 推断，未实测：退出信号量的 give 可立即引发抢占 | S2 一致性用例：join 后立即在同一线程对象上重建，循环 1000 次 |

### 2.6 对可移植性有利与不利的事实

有利的事实决定了方案可以做得薄。

- 线程生命周期契约已是可移植形态：关闭信号为原子标志加哑消息，join 有界，失败不 abort（`docs/zh-CN/30-核心模块/38-线程服务生命周期约定.md:22-25`、`tests/LIFECYCLE_CONTRACTS.md:45-49`）。
- 定时器到期回调已按 ISR 约束编写；ISR 发布契约明确为「只 slab、不堆、不锁」。
- 内核 API 调用点集中，约 47 种函数；日志只用 4 级宏。

不利的事实决定了 S3 的体量。

- 公共头按值内嵌内核对象与栈，`ipc_service_t` 最重（`include/zeplod/ipc_service.h:115-229`）。
- 配置、日志、原子、测试四个面的体量远大于内核 API。
- `k_poll` 与延迟工作是 Zephyr 特有机制。
- 存在零初始化内核对象假设与优先级数值方向的隐含假设。
- 6 个文件里中立代码与平台代码混在一起：`src/services/sys_watchdog.c`、`sys_diag.c`、`sys_memory.c`、`sys_log.c`、`src/app/app_kv.c`、`src/app/app_main.c`。
- 有 6 个伪 CONFIG 宏在仓库的任何 Kconfig 里都没有定义：`CONFIG_EVENT_DEBUG_TRACK_COUNT`、`CONFIG_EVENT_QUEUE_HIGH_WATERMARK`、`CONFIG_EVENT_SYSTEM_LOG_MINIMAL`、`CONFIG_MODULE_MAX_EVENT_SUBSCRIPTIONS`、`CONFIG_MODULE_MANAGER_COMPAT_NO_AUTO_INIT`、`CONFIG_SYS_MEMORY_DEBUG`（`include/zeplod/sys_memory.h`）。另有 `CONFIG_APPLICATION_INIT` 只出现在注释里（`src/modules/ipc_service/ipc_service_example.c:281`）。这 7 个属存量问题，S3 只登记，不顺手修；边界脚本用豁免清单放行前 6 个（D15）。

## 3. 目标 RTOS 能力对照

### 3.1 能力矩阵

表 4 按 §2.2 的语义逐项对照六个 RTOS。

**表 4　RTOS 能力对照**

| 能力 | Zephyr 4.3.0 | FreeRTOS-Kernel V11.3.3 | RT-Thread v5.3.0 | CMSIS-RTX5 5.9.1 | ThreadX 6.5.2 | NuttX 13.1.1 |
| --- | --- | --- | --- | --- | --- | --- |
| 许可证 | Apache-2.0 | MIT | Apache-2.0 | Apache-2.0 | MIT | Apache-2.0 |
| 优先级方向 | 小=高 | 大=高 | 小=高 | 大=高 | 小=高 | 大=高 |
| 全静态分配 | 原生 | 需 `configSUPPORT_STATIC_ALLOCATION` | 原生 `rt_*_init` 系列 | 属性块传入 `cb_mem`、`stack_mem` | 原生 `tx_*_create` | 栈大小由创建参数给定；未见用户提供 TCB 的 API |
| 优先级继承互斥 | 原生 | 原生 | 原生 | 需 `osMutexPrioInherit` | 需 `TX_INHERIT`；互斥可递归 | `nxmutex` 默认 |
| ISR 入队 | `k_msgq_put` | `xQueueSendFromISR` | `rt_mq_send` | `osMessageQueuePut`，超时须为 0 | `tx_queue_send`，仅 `TX_NO_WAIT` | 未核实 |
| 队列单条消息上限 | 未见限制 | 未见限制 | 未见限制 | 未见限制 | 16 个 32 位字 | 未核实 |
| 队列清空 | `k_msgq_purge` | `xQueueReset` | `rt_mq_control(RT_IPC_CMD_RESET)` | `osMessageQueueReset` | `tx_queue_flush` | 无 flush 或 reset API |
| 等待队列非空且不取走 | `k_poll` | `xQueuePeek` | 无 peek API | 无 | 无 | 未核实 |
| 带超时的 join | 原生 | 无 join | 无 join | 有 join，无超时 | 无 join | 有 `pthread_join`，无超时 |
| 软件定时器回调上下文 | 时钟 ISR（见 A6） | 定时器守护任务 | 默认时钟 ISR；软定时器线程 | 定时器线程或中断 | 默认系统定时器线程；可配置到 ISR | 未完全核实 |
| 固定块内存池 | `k_mem_slab` | 无 | `rt_mp` | `osMemoryPool` | `tx_block_pool` | mempool |
| 原子操作 | `atomic_*` | `atomic.h` | `rtatomic.h` | OS 层无 | 无 | `atomic_*` |
| 带恢复值的关中断 | `irq_lock` | port 层 `portSET_INTERRUPT_MASK` | `rt_hw_interrupt_disable` | RTOS2 API 无，需 CMSIS-Core 内建函数 | `tx_interrupt_control` | `enter_critical_section` |
| ISR 判定 | `k_is_in_isr` | 无统一 API，由 port 定义 | `rt_interrupt_get_nest` | RTOS2 API 无，需 CMSIS-Core 内建函数 | 未见公开 API | `up_interrupt_context` |
| 延迟工作 | `k_work` | 无 | `rt_workqueue` | 无 | 无 | `work_queue` |
| 链接段自动初始化 | `SYS_INIT` | 无 | `INIT_xxx_EXPORT` | 无 | 无 | 无 |
| 配置方式 | Kconfig | `FreeRTOSConfig.h` | Kconfig | `RTX_Config.h` | `tx_user.h` | Kconfig |
| 官方构建 | CMake + west | CMake | SCons，可生成 CMake 工程 | 无 CMake | CMake | Make 为主，另有 CMake（成熟度未核实） |
| 自带 shell 与日志 | 有 | 无 | finsh 与 ulog | 无 | 未见 | NSH 与 syslog |
| 主机仿真 | native_sim | POSIX 与 MSVC-MingW port | simulator 与 QEMU BSP | 未核实 | 有 Linux port | `sim` 板 |
| 官方测试设施 | ztest 与 twister | CMock | utest | CMSIS-RTOS Validation | 未核实 | ostest、cmocka、unity |

### 3.2 对照结论

矩阵给出六个直接影响 OSAL 契约的结论。

1. **优先级方向三比三分裂**。Zephyr、RT-Thread、ThreadX 是数值小者优先；FreeRTOS、RTX5、NuttX 相反。框架只能写逻辑优先级，由 port 映射。
2. **带超时的 join 只有 Zephyr 原生支持**。五个候选里两个有无超时的 join，三个没有。OSAL 必须自带 join 的包装实现，且不能依赖强制 abort。
3. **「等待队列非空」与「队列清空」不是通用能力**。前者只有 Zephyr 与 FreeRTOS 原生支持，后者 NuttX 没有。两者都要由 port 以等价手段实现，或由公共代码兜底。
4. **定时器回调上下文不统一**。ISR 与定时器线程两种都有，官方一致要求回调内不阻塞。OSAL 契约取最严口径：回调按 ISR 约束编写。
5. **ThreadX 的队列单条消息上限是 64 字节**。框架的消息若超过这个尺寸，ThreadX port 的消息队列需要自行实现。
6. **周边设施的差异比内核大**。自动初始化、配置方式、shell、日志、主机仿真在六个 RTOS 上各不相同，这部分是移植工作量的主要来源。

### 3.3 核实口径

- Zephyr 列取自本仓库代码的调用方式。
- FreeRTOS 与 RT-Thread 两列依据官方仓库固定 tag 的原始文件核实：FreeRTOS-Kernel V11.3.3、rt-thread v5.3.0，来源为 github.com/FreeRTOS/FreeRTOS-Kernel 与 github.com/RT-Thread/rt-thread 的 `include/`、`src/`、`documentation/` 目录。
- CMSIS-RTX5、ThreadX、NuttX 三列依据官方文档与固定 tag 源码核实：RTX5 pack v5.9.1 与 CMSIS_6 v6.4.0、ThreadX v6.5.2.202603b、nuttx-13.1.1，来源为 arm-software.github.io/CMSIS_6、arm-software.github.io/CMSIS-RTX、threadx.io、nuttx.apache.org/docs 及对应 GitHub 仓库。
- 以上核实由资料检索代理完成，主控未逐条复核。标「未核实」或「未见」的条目不得作为设计依据，对应 port 开工前须补查。

## 4. 方案

### 4.1 分层与目录

```text
应用与业务模块    src/app、src/modules/*            只 include <zeplod/*.h>
---------------------------------------------------------------
框架核心与服务    src/core、src/data_bus、
                  src/modules/{ipc_service,...}、
                  src/services                    只 include <zeplod/zepl_os/*.h>
---------------------------------------------------------------
ZEPLOD OSAL       include/zeplod/zepl_os/          统一 API，RTOS 中立
---------------------------------------------------------------
port 实现         src/osal/port/<rtos>/            每个 RTOS 一个
                  src/osal/common/                 缺原生能力时的公共实现
---------------------------------------------------------------
平台服务后端      shell、键值存储、故障钩子、       按需，钩子或白名单文件
                  看门狗、重启、网络、OTA
```

目录落点如下。

```text
include/zeplod/zepl_os/      统一 API 公共头
  zepl_os.h                  汇总入口，框架代码只 include 这一个
  zepl_os_types.h            超时、返回码、句柄类型
  zepl_os_thread.h  zepl_os_sync.h  zepl_os_msgq.h  zepl_os_mem.h
  zepl_os_timer.h   zepl_os_time.h   zepl_os_atomic.h zepl_os_isr.h
  zepl_os_init.h    zepl_os_dwork.h（可选能力）
  zepl_os_cfg.h     zepl_os_log.h    zepl_os_assert.h zepl_os_util.h
  port/zepl_os_port.h        port 选择器
  port/zephyr/               Zephyr 的类型别名与 inline 直通
src/osal/
  common/                    join 包装、slab、延迟工作等公共实现
  port/zephyr/               Zephyr port，全部是头文件，没有 .c
tests/osal/                  OSAL 一致性测试，每个 port 都跑
ports/<rtos>/                非 Zephyr 的构建入口、配置样例、板级胶水
```

「中立集」是边界门禁的检查范围，必须做到零 Zephyr 直接依赖。

- `src/core/**`、`src/data_bus/**`、`src/osal/common/**` 与 `src/osal/` 的顶层文件。
- `src/modules/` 下 ipc_service、module_manager、recovery、feature_gate、provisioning、connectivity、ota、factory、remote_ops 中不在白名单内的文件。
- `src/services/**` 中不在白名单内的文件；`src/app/**` 中不在白名单内的文件。
- `src/modules_examples/example_module_{a,b,ipc,multi_dep}.c`。
- `include/zeplod/**` 全部公共头，但不含 `include/zeplod/zepl_os/port/zephyr/**`；`tests/**` 中除 `tests/compat/**` 外的文件。

「平台文件白名单」允许直接使用 Zephyr API。白名单以**文件**为单位登记在边界脚本的配置里：一个文件要么整份中立，要么整份属于平台，不做段级登记。S3 的 2e 波结束时名单如下。

- shell 界面（整份平台）：`src/app/app_shell.c`、`src/app/app_version.c`、`src/modules/connectivity/connectivity_shell.c`、`src/modules/factory/factory_mode_shell.c`、`src/modules/provisioning/provisioning_shell.c`、`src/modules/remote_ops/remote_ops_shell.c`，以及从 `src/services/sys_diag.c` 拆出的 shell 命令文件。
- 存储与 OTA 实现：从 `src/app/app_kv.c` 拆出的 settings 后端文件、`src/modules/ota/ota_transport_mcuboot.c`、`ota_transport_mcumgr_smp.c`。
- 网络后端：`connectivity_backend_wifi.c`、`connectivity_backend_ethernet.c`、`connectivity_backend_cellular.c`。
- 驱动与设备树：从 `src/services/sys_watchdog.c` 拆出的硬件路径文件、`src/modules_examples/example_module_gpio.c`、`example_module_uart.c`。
- 控制台输出：从 `src/services/sys_log.c`、`src/services/sys_memory.c`（10 处 `printk` 的转储路径）、`src/app/app_main.c`（banner）拆出的输出文件。

§2.6 列出的 6 个混合文件在 2e 波拆分为「中立主体加同目录的 `*_zephyr.c`」，中立主体通过 §4.11 的钩子调用平台实现。白名单按文件登记后，边界脚本才能自动判定，见 D13。

两个 Zephyr port 目录，即 `include/zeplod/zepl_os/port/zephyr/**` 与 `src/osal/port/zephyr/**`，是 OSAL 的 Zephyr 实现本身，天然包含 Zephyr 头，**不属于中立集**。边界脚本只扫描 C/H 文件，范围就是上面的中立集减去白名单。

### 4.2 命名

API 前缀取 `zepl_os_`，与 `zepl_lock_*`、`zepl_state_machine_*` 同属框架内部命名空间，区别于面向应用的 `sys_*` 与 `event_*`。类型为 `zepl_os_<对象>_t`，宏为 `ZEPL_OS_*`，初始化宏为 `ZEPL_INIT_DEFINE`，平台相关的通用宏为 `ZEPL_IS_ENABLED`、`ZEPL_ASSERT`、`ZEPL_BUILD_ASSERT`、`ZEPL_LOG_*`。目录名保留 `osal`，便于与文档中的「OSAL」一词对应。

### 4.3 Zephyr port 的形态

Zephyr port 只做两件事：类型别名与 inline 直通。

```c
typedef struct k_mutex zepl_os_mutex_t;
typedef k_timeout_t   zepl_os_timeout_t;
typedef atomic_t      zepl_os_atomic_t;

static inline int zepl_os_mutex_lock(zepl_os_mutex_t* m, zepl_os_timeout_t t) {
    return k_mutex_lock(m, t);
}
```

这样做的结果是：公共结构体布局不变，Zephyr 上编译出的代码与迁移前一致，现有应用即使直接对这些字段调用 Zephyr API 也仍能编译。代价是 Zephyr port 与其他 port 的结构不同，公共实现（join 包装、slab 等）在 Zephyr 的产品构建里不会被编译。它们另以对照实现的形式在 Zephyr 上跑同一套一致性测试（S2 的 OSAL-021）。这个取舍见 D3。`src/osal/port/zephyr/` 只含内核 OSAL 的别名与直通；平台服务的 Zephyr 实现留在业务目录，按文件登记白名单。

### 4.4 OSAL API 契约

通用约定有九条。

- 超时值类型为 `zepl_os_timeout_t`，只能用 `ZEPL_OS_NO_WAIT`、`ZEPL_OS_FOREVER`、`ZEPL_OS_MS(n)`、`ZEPL_OS_SEC(n)` 构造，用 `ZEPL_OS_TIMEOUT_EQ` 比较，不做算术。
- 返回值为 0 表示成功，负 errno 表示失败。`-EAGAIN` 为超时或暂不可得，`-ENOMEM` 为内存不足，`-EINVAL` 为参数错误，`-ENOTSUP` 为该 port 不具备此能力。`zepl_os_types.h` 必须先 `#include <errno.h>`，再为可能缺失的 `-ENOMSG`、`-EDEADLK`、`-ENOTSUP`、`-ECANCELED`、`-EALREADY`、`-ESHUTDOWN` 提供 `#ifndef` 兜底数值定义（避开宿主 libc 已有 errno 区间），确保 MSVC/MinGW 与嵌入式 C 库下常量一致；FreeRTOS 与 RT-Thread port 负责将原生返回值（含 `rt_err_t`）映射为同一套负 errno。
- 上下文分线程（T）与 ISR（I）两种。带 `_from_isr` 后缀的接口（`zepl_os_sem_give_from_isr`、`zepl_os_msgq_put_from_isr`）契约为 **T/I 非阻塞安全**：既可在硬 ISR 调用，也可在线程上下文及软件定时器线程回调（如 FreeRTOS Timer Daemon）内调用；FreeRTOS port 内部按 `zepl_os_is_in_isr()` 分流 `FromISR` 与 0 超时普通 API，Zephyr 与 RT-Thread port 直接透传。未标注 ISR 的接口一律只允许线程上下文。
- 提供对称反初始化原语 `zepl_os_{thread,mutex,sem,msgq,timer}_deinit()`，用于全局/模块重复 `init` 前或销毁前显式释放内核对象登记；Zephyr port 上为空 `static inline`（零开销），RT-Thread port 上调对应 `rt_*_detach`，FreeRTOS port 上调对应 `Delete`/清理。**全部 5 个 `zepl_os_*_deinit()` 均须保证对全零未初始化控制块为空操作安全返回**（并在 S2 OSAL-021 用例实测覆盖）。
- 栈大小单位统一为字节。
- 非零超时向上取整到至少 1 tick，在任何 tick 率下都不等价于 `ZEPL_OS_NO_WAIT`。
- 除 Zephyr port 外，各 port 以单核为目标；SMP 支持不在 S0–S5a 的范围内。
- `ZEPL_OS_TIMER_RUNS_IN_ISR` 编译期能力宏标识定时器到期回调是否运行在硬 ISR（Zephyr 为 1，FreeRTOS 为 0，RT-Thread 按 `RT_USING_TIMER_SOFT` 取值）；无论取值如何，框架定时器回调一律按「禁阻塞、禁持互斥锁」最严口径编写，仅在测试判定 ISR 上下文时使用该宏。
- `zepl_os_atomic_t` 的位数与对齐由 port 保证至少 32 位；`zepl_os_atomic_cas` 按值传旧值（不回写），与全仓现有调用同形。

类型一览如下，Zephyr 上都是对应内核类型的别名。

- 线程控制块 `zepl_os_thread_t`（对应 `struct k_thread`），线程标识 `zepl_os_thread_id_t`（对应 `k_tid_t`；FreeRTOS 为 `TaskHandle_t`，RT-Thread 为 `rt_thread_t`）；栈 `zepl_os_stack_t`（对应 `k_thread_stack_t`）。统一用 `zepl_os_thread_get_id(t)` 与 `zepl_os_thread_self()` 比较线程身份，使 `main` 或非 Zeplod 创建的外部原生线程无需包装 `zepl_os_thread_t` 即可参与 `lock_order`、`ipc_service`、`sys_watchdog` 的线程判等。
- 互斥锁 `zepl_os_mutex_t`、信号量 `zepl_os_sem_t`、自旋锁 `zepl_os_spinlock_t` 及其 key 类型 `zepl_os_spinlock_key_t`、关中断的 key 类型 `zepl_os_irq_key_t`。
- 消息队列 `zepl_os_msgq_t` 及属性 `zepl_os_msgq_attrs_t`、固定块池 `zepl_os_slab_t`、定时器 `zepl_os_timer_t`。
- 超时 `zepl_os_timeout_t`、截止时间 `zepl_os_deadline_t`（对应 `k_timepoint_t`）。
- 原子 `zepl_os_atomic_t` 与 `zepl_os_atomic_val_t`。
- 可选的延迟工作 `zepl_os_work_t`、`zepl_os_dwork_t`、`zepl_os_workq_t` 与回调签名 `typedef void (*zepl_os_dwork_fn_t)(zepl_os_work_t *work)`。

表 5 到表 11 列出全部接口，按表分计为：表 5（9）、表 6（14）、表 7（9）、表 8（6）、表 9（12）、表 10（14），共 **64** 个函数（含 5 个 `deinit` 与 `thread_get_id`），另有表 11 可选延迟工作 5 个。

**表 5　线程 `zepl_os_thread.h`**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `zepl_os_thread_create(t, stack, stack_size, entry, arg, prio, delay)` | T | 返回 `zepl_os_thread_id_t`（失败返回 `NULL`）。`entry` 签名为 `zepl_os_thread_entry_t`（`void (*)(void *arg)`），Zephyr port 用单一 `static` 跳板桥接三参 `k_thread_entry_t`（禁止函数指针强转）。`delay` 为 `ZEPL_OS_FOREVER` 时创建为挂起态。`prio` 是逻辑优先级，数值小者优先 |
| `zepl_os_thread_start(t)` | T | 启动挂起态线程 |
| `zepl_os_thread_join(t, timeout)` | T | 线程退出后返回 0，可重复 join；返回 0 后被 join 线程不再访问其栈与控制块，控制块可立即复用或 `deinit`；超时 `-EAGAIN`；join 自身 `-EDEADLK`。不承诺强制终止 |
| `zepl_os_thread_deinit(t)` | T | 清理已 join 线程的退出信号量与内核对象登记；对全零未创建对象为空操作安全返回（Zephyr 上为空 `static inline`） |
| `zepl_os_thread_get_id(t)`、`zepl_os_thread_self()` | T | 返回 `zepl_os_thread_id_t`，`main` 与外部原生线程同样返回有效且可判等的标识；对未创建或已 `deinit` 的控制块调用 `thread_get_id` 返回值保证不等于任何存活线程的 `thread_self()`（FreeRTOS/RT-Thread 返回 `NULL`，Zephyr 直通返回 `(k_tid_t)t`），传给外部监控 API 前须由 `created`/`started` 门控 |
| `zepl_os_thread_set_name(t, name)` | T | 无命名能力的 port 返回 `-ENOTSUP` |
| `zepl_os_thread_yield()`、`zepl_os_thread_sleep(timeout)` | T | 让出 CPU；定时休眠 |
| `ZEPL_OS_STACK_DEFINE(name, size)`、`ZEPL_OS_STACK_ARRAY_DEFINE(name, count, size)`、`ZEPL_OS_STACK_SIZEOF(name)` | — | 静态栈与栈数组的定义、字节大小，对应 `K_THREAD_STACK_DEFINE`、`K_THREAD_STACK_ARRAY_DEFINE` 与 `K_THREAD_STACK_SIZEOF` |
| `ZEPL_OS_KSTACK_MEMBER(name, size)`、`ZEPL_OS_KSTACK_SIZEOF(name)` | — | 结构体内嵌栈的成员与字节大小，对应 `K_KERNEL_STACK_MEMBER` 与 `K_KERNEL_STACK_SIZEOF`；其他 port 把两套宏映射为同一种对齐数组。两套宏成对使用，禁止交叉：`STACK_DEFINE` 配 `STACK_SIZEOF`，`KSTACK_MEMBER` 配 `KSTACK_SIZEOF`，`zepl_os_thread_create` 的 `stack_size` 取对应宏的返回值。保留两套宏的原因见 D12 |

**表 6　同步 `zepl_os_sync.h`**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `zepl_os_mutex_init(m)`、`zepl_os_mutex_deinit(m)`、`zepl_os_mutex_lock(m, timeout)`、`zepl_os_mutex_unlock(m)` | T | 优先级继承，不可重入；超时 `-EAGAIN`；销毁或重建前须先 `deinit` 且禁止持锁 `deinit`/`memset` |
| `ZEPL_OS_MUTEX_DEFINE(name)` | — | 静态初始化的互斥锁 |
| `ZEPL_OS_SEM_DEFINE(name, initial, max)` | — | 静态初始化的信号量，对应 `K_SEM_DEFINE` |
| `zepl_os_sem_init(s, initial, max)`、`zepl_os_sem_deinit(s)`、`zepl_os_sem_give(s)`、`zepl_os_sem_give_from_isr(s)`、`zepl_os_sem_take(s, timeout)`、`zepl_os_sem_reset(s)` | init、deinit、give、reset、take 为 T；`give_from_isr` 为 T/I | `ZEPL_OS_SEM_MAX_LIMIT` 表示不设上限；take 暂不可得与超时均返回 `-EAGAIN`；`give_from_isr` 在线程/定时器任务/ISR 上下文均非阻塞安全 |
| `zepl_os_spin_lock(sl)`、`zepl_os_spin_unlock(sl, key)` | T/I | 短临界区，返回并恢复 key；不可重入 |
| `zepl_os_irq_lock()`、`zepl_os_irq_unlock(key)` | T/I | 关中断并恢复；只用于保护与 ISR 共享的少量数据 |

**表 7　消息队列 `zepl_os_msgq.h`**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `zepl_os_msgq_init(q, storage, storage_size, msg_size, max_msgs)`、`zepl_os_msgq_deinit(q)` | T | 存储由调用方提供，大小用 `ZEPL_OS_MSGQ_STORAGE_SIZE(msg_size, count)` 计算（必须为编译期整型常量表达式，专算存储缓冲本身：RT-Thread 计入每条消息的 `struct rt_mq_message` 指针头与对齐填充；控制块内置通知对象计入 `zepl_os_msgq_t` 大小）；`msg_size` 超过 port 上限 `ZEPL_OS_MSGQ_MAX_MSG_SIZE` 时编译期报错 |
| `zepl_os_msgq_put(q, data, timeout)` | T | 立即失败 `-ENOMSG`，等待后仍满 `-EAGAIN` |
| `zepl_os_msgq_put_from_isr(q, data)` | T/I | 恒不阻塞，满则 `-ENOMSG`；在 ISR 及定时器任务回调中均安全 |
| `zepl_os_msgq_get(q, data, timeout)` | T | 不等待且空 `-ENOMSG`，等待后仍空 `-EAGAIN` |
| `zepl_os_msgq_purge(q)` | T | 丢弃队列中的未读消息，并复位内置通知信号量使其与清空后的队列一致；对等待中的发送者有什么影响，由 port 记入已知差异表 |
| `zepl_os_msgq_num_used_get(q)`、`zepl_os_msgq_get_attrs(q, attrs)` | T/I | 当前消息数；`attrs` 为 `zepl_os_msgq_attrs_t`，含消息大小、容量与已用数的快照 |
| `zepl_os_msgq_wait_data(q, timeout)` | T | 只等待，不消费。返回 0 仅表示等待期间队列出现过数据，调用方必须重试 `get` 并以其结果为准；超时 `-EAGAIN`。Zephyr port 用 `k_poll`；FreeRTOS port 用 `xQueuePeek`；无 peek 的 RTOS（如 RT-Thread）在 `zepl_os_msgq_t` 内置**二值通知信号量（max=1）+ 非空复核**：`put`/`put_from_isr` 成功后对二值信号量 `give`（饱和到 1）；`wait_data` 先检查 `num_used_get(q) > 0`，非空直接返回 0，否则 `sem_take(notify_sem, timeout)` 且**不再 `give` 回去**（仅唤醒后由调用方循环 `get` 复核）；`purge` 时同步 `sem_reset(notify_sem)`。此模式杜绝了计数信号量泄漏导致的永久忙等活锁，亦不采用「取出后回灌」 |

**表 8　内存 `zepl_os_mem.h`**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `ZEPL_OS_SLAB_DEFINE(name, block_size, count, align)` | — | 固定块池的静态定义；现有 15 处的 `align` 均为 `sizeof(void*)` |
| `zepl_os_slab_alloc(s, &block, timeout)` | T/I | I 上下文必须传 `ZEPL_OS_NO_WAIT`；无空闲块 `-ENOMEM`，等待后仍无 `-EAGAIN` |
| `zepl_os_slab_free(s, block)` | T/I | 归还 `void *block` 指针（与 Zephyr `k_mem_slab_free(s, block)` 及全仓调用同形） |
| `zepl_os_slab_num_used_get(s)`、`zepl_os_slab_num_free_get(s)` | T | 统计 |
| `zepl_os_heap_alloc(size)`、`zepl_os_heap_free(p)` | T | 可变长分配，禁止在 ISR 使用 |

**表 9　定时器与时间 `zepl_os_timer.h`、`zepl_os_time.h`**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `zepl_os_timer_init(t, expiry_fn, stop_fn)`、`zepl_os_timer_deinit(t)` | T | 初始化与反初始化，与 `k_timer_init` 同为三参数；重建或销毁前须先 `stop` 并 `deinit` |
| `zepl_os_timer_start(t, duration, period)`、`zepl_os_timer_stop(t)` | T | 参数为超时值；到期回调可能运行在 ISR 或定时器线程，只能调用非阻塞与 `_from_isr` 原语。`zepl_os_timer_stop` 在 FreeRTOS 等队列命令型定时器实现上可能异步生效，调用方等待在飞回调收尾时（如 `event_timer.c:457-460,657-660`）在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` 下必须用短睡眠退避（`zepl_os_thread_sleep(ZEPL_OS_MS(1))`）保证低优先级定时器线程获调度，在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 1` 下保持原 `busy_wait(50)` 快速路径 |
| `zepl_os_uptime_get()`、`zepl_os_uptime_get_32()` | T/I | 毫秒，单调 |
| `zepl_os_deadline_calc(timeout)`、`zepl_os_deadline_timeout(d)`、`zepl_os_deadline_expired(d)` | T | 绝对截止时间，替代 `sys_timepoint_*` |
| `zepl_os_cycle_get_64()`、`zepl_os_hw_cycles_per_sec()`、`zepl_os_busy_wait(us)` | 可选 | 由能力宏 `ZEPL_OS_HAS_CYCLE64`、`ZEPL_OS_HAS_BUSY_WAIT` 在编译期门控；无能力时调用方走回退路径，延迟统计改用 uptime |

**表 10　原子、ISR、初始化、配置、日志与工具 `zepl_os_atomic.h`、`zepl_os_isr.h`、`zepl_os_init.h`、`zepl_os_cfg.h`、`zepl_os_log.h`、`zepl_os_assert.h`、`zepl_os_util.h`**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `zepl_os_atomic_get`、`set`、`inc`、`dec`、`add`、`clear` | T/I | 与 Zephyr `atomic_*` 同形，完整名为 `zepl_os_atomic_<操作>` |
| `zepl_os_atomic_cas(target, old_val, new_val)` | T/I | 按值传入预期旧值 `old_val`（不回写），成功返回 `true`，与 Zephyr `atomic_cas` 及全仓 19 处调用同形 |
| `zepl_os_atomic_test_and_set_bit`、`zepl_os_atomic_clear_bit` | T/I | 位操作；若目标 port 原子库（如 FreeRTOS `atomic.h`）仅提供字级 `CompareAndSwap` 而无单 bit 接口，port 内以字级 CAS 循环实现 |
| `zepl_os_is_in_isr()` | T/I | ISR 判定 |
| `ZEPL_INIT_DEFINE(fn, prio)` | — | Zephyr 上展开为 `SYS_INIT(fn, POST_KERNEL, prio)`；其他 port 登记到初始化表，`prio` 小者先执行 |
| `ZEPL_OS_ALIGNED(n)`、`ZEPL_OS_NOINIT` | — | 对齐与保留 RAM 的存储修饰，对应 `__aligned` 与 `__noinit`（涉及类型对齐参数时优先使用 C11 `_Alignof(T)` 而非 GCC 扩展 `__alignof__`）；`ZEPL_OS_NOINIT` 在目标链接脚本提供 `.noinit` 段时置入该段，在主机仿真（无自定义链接脚本时）退化为空修饰，S3 移除 `sys_fault_dump.c:19` 的 `<zephyr/linker/sections.h>` |
| `ZEPL_IS_ENABLED(x)`、`ZEPL_BUILD_ASSERT(cond, msg)`、`ZEPL_ASSERT(cond, msg)`、`ZEPL_ASSERT_NO_MSG(cond)` | — | 配置判定与断言，Zephyr 上直通 `IS_ENABLED`、`BUILD_ASSERT`、`__ASSERT`、`__ASSERT_NO_MSG` |
| `ZEPL_LOG_MODULE_REGISTER(name, level)`、`ZEPL_LOG_MODULE_DECLARE(name, level)`、`ZEPL_LOG_LEVEL_ERR`、`ZEPL_LOG_LEVEL_WRN`、`ZEPL_LOG_LEVEL_INF`、`ZEPL_LOG_LEVEL_DBG` 与 `ZEPL_LOG_*` 输出宏 | — | 日志宏与级别常量，见 §4.7 |
| `ZEPL_ARG_UNUSED(x)`、`ZEPL_ARRAY_SIZE(a)`、`ZEPL_CONTAINER_OF(ptr, type, field)`、`ZEPL_MIN(a, b)`、`ZEPL_MAX(a, b)`、`ZEPL_BIT(n)`、`ZEPL_OS_ATOMIC_INIT(v)` | — | 工具宏，Zephyr 上直通 `ARG_UNUSED`、`ARRAY_SIZE`、`CONTAINER_OF`、`MIN`、`MAX`、`BIT`、`ATOMIC_INIT` |
| `zepl_os_get_le16(p)`、`zepl_os_get_le32(p)`、`zepl_os_put_le16(p, v)`、`zepl_os_put_le32(p, v)` | — | 小端读写，对应 `sys_get_le*` 与 `sys_put_le*` |

**表 11　延迟工作 `zepl_os_dwork.h`（可选能力）**

| 接口 | 上下文 | 契约 |
| --- | --- | --- |
| `zepl_os_workq_start(wq, stack, size, prio, name)` | T | 启动私有工作队列线程 |
| `zepl_os_dwork_init(dw, fn)`、`zepl_os_dwork_schedule(dw, delay)` | T | 初始化（`fn` 类型为 `zepl_os_dwork_fn_t`，即 `void (*)(zepl_os_work_t *work)`）；投递到系统工作队列延迟执行 |
| `zepl_os_dwork_reschedule(wq, dw, delay)` | T | 投递到私有工作队列；对同一项重复调度只保留最后一次 |
| `zepl_os_dwork_cancel_sync(dw)` | T | 取消并等待执行中的处理函数结束，同步对象由 port 内部提供；不得在该工作队列线程内调用 |

只有 connectivity 模块使用延迟工作，含 `k_work_schedule` 与 `k_work_reschedule_for_queue` 两种用法（`src/modules/connectivity/connectivity_module.c:215-217`）。Zephyr port 直通 `k_work`。可选能力一律用 Kconfig 符号表达：各 port 的 Kconfig 片段声明 `ZEPL_OS_HAS_DWORK` 这类能力符号，依赖它的模块选项写 `depends on`；无此能力的 port 上 connectivity 模块整体不可选，见 D6。

### 4.5 可移植性硬规则

以下五条从 §2.2 的语义提炼，写入 OSAL 头文件注释与移植指南，边界脚本与评审清单按此检查。

1. 线程退出只走协作路径：置关闭标志、唤醒阻塞点、有界 join。OSAL 不提供强制 abort 的可移植承诺。
2. 定时器到期回调按最严非阻塞口径编写（禁阻塞、禁取互斥锁），且不假定自己一定处于硬 ISR；需要线程上下文的工作交给服务线程执行，事件系统从定时器/ISR 路径发布必须显式走 `event_publish_from_isr()` 并直达无锁入队分支。
3. ISR 路径禁止堆分配、互斥锁与阻塞，发布只走 `event_publish_from_isr()`；`_from_isr` 原语须同时支持硬 ISR 与定时器任务上下文。
4. 内核对象一律显式初始化或用 `ZEPL_OS_*_DEFINE` 静态初始化。严禁依赖 BSS 零初始化互斥锁直接加锁，亦严禁在未解锁、未调用 `zepl_os_*_deinit()` 前对含已初始化内核对象的结构体执行 `memset` 或重复 `init`。
5. 超时值不做算术，优先级只写 Kconfig 逻辑值。

### 4.6 配置层

`zepl_os_cfg.h` 是配置的唯一入口，做四件事。

1. 引入平台配置。Zephyr 上 include `<zephyr/autoconf.h>`；其他平台 include 由 Kconfig 生成的 `zepl_autoconf.h`。框架代码继续使用现有的 `CONFIG_*` 宏名，不改名。
2. 提供 `ZEPL_IS_ENABLED`、`ZEPL_BUILD_ASSERT`、`ZEPL_ASSERT`。Zephyr 上是 `IS_ENABLED`、`BUILD_ASSERT`、`__ASSERT` 的别名。
3. 把中立集直接引用的 Zephyr 自带 `CONFIG_*` 符号收敛为 Zeplod 自己的能力宏，由各 port 给值。主控用只读原型在中立集内查出 9 个，分三种处理。
   - 改为能力宏的 4 个：`CONFIG_64BIT` 改为 `ZEPL_CFG_64BIT`（`include/zeplod/event_system.h`），`CONFIG_DEBUG` 改为 `ZEPL_CFG_DEBUG`（`src/services/sys_watchdog.c`），`CONFIG_THREAD_NAME` 改为 `ZEPL_OS_HAS_THREAD_NAME`，`CONFIG_MCUBOOT_IMG_MANAGER` 改为 `ZEPL_HAS_MCUBOOT`。
   - 由各 port 的 Kconfig 片段用同名符号提供的 3 个平台参数：`CONFIG_SYS_CLOCK_TICKS_PER_SEC`、`CONFIG_MAIN_STACK_SIZE`、`CONFIG_HEAP_MEM_POOL_SIZE`，都只在 `include/zeplod/app_config.h` 出现。
   - 只出现在将被拆分文件里的 2 个：`CONFIG_SHELL`（`src/services/sys_diag.c` 的 shell 段）、`CONFIG_SEGGER_RTT`（`src/services/sys_log.c` 的输出段），拆分后留在平台文件中。

`CONFIG_WATCHDOG` 不在此列。根 `Kconfig:685` 已经用 `config WATCHDOG` 做了声明，它与 Zephyr 的同名符号合并，本身就是 Zeplod 可见的开关；`src/services/sys_watchdog.c` 与 `tests/test_sys_watchdog.c` 继续用它，不需要另设能力宏。
4. 把 port 的能力符号转成编译期宏。各 port 的 Kconfig 片段声明 `ZEPL_OS_HAS_DWORK` 这类 bool 符号，`zepl_os_cfg.h` 按 `APP_CONFIG_*` 的现有做法把它们映射成同名的 `ZEPL_OS_HAS_*` 宏。本文各处提到的 `ZEPL_OS_HAS_*` 都指这组宏。

非 Zephyr 平台沿用 Kconfig 的理由是 `conf/` 下已有 27 个配置片段和配套文档，另起一套会产生两份默认值。7 个 Kconfig 文件引用了 21 个 Zephyr 自带符号：5 处 `select` 改为端口条件，其余 `depends on` 改为依赖 port 能力符号，避免这些选项在非 Zephyr 平台被静默禁用。这需要原型验证（A3）。

### 4.7 日志层

`ZEPL_LOG_MODULE_REGISTER(name, level)`、`ZEPL_LOG_MODULE_DECLARE(name, level)` 与 `ZEPL_LOG_INF`、`ZEPL_LOG_WRN`、`ZEPL_LOG_ERR`、`ZEPL_LOG_DBG` 四个输出宏（`SYS_LOG_HEXDUMP_*` 属于 `include/zeplod/sys_log.h` 自有宏，不依赖 Zephyr `LOG_HEXDUMP_*`）。`level` 参数必须保留，因为现有 59 处注册用了 6 种不同的级别表达式（表 2）。只给 `name` 的形式对应 `src/` 中 1 处无级别注册（`src/modules/ipc_service/ipc_service_example.c:35`）与 `tests/` 中 20 处：Zephyr 上展开为单参数的 `LOG_MODULE_REGISTER(name)`，其他平台取全局默认级别。级别常量 `ZEPL_LOG_LEVEL_ERR`、`ZEPL_LOG_LEVEL_WRN`、`ZEPL_LOG_LEVEL_INF`、`ZEPL_LOG_LEVEL_DBG` 对应 Zephyr 的同名常量（现有 `LOG_LEVEL_WRN` 1 处，`src/core/lock_order.c:30`）。Zephyr 上这些宏原样展开为对应的 `LOG_*`，行为不变。其他平台上按模块编译期级别过滤后，调用 port 提供的 `zepl_os_log_output()` 输出。该输出必须能在 ISR 内调用且不阻塞，因为现有 ISR 发布路径会打日志（`src/data_bus/data_bus_channel.c:649`）。`sys_log` 保持独立通道不变。

### 4.8 初始化层

31 处 `SYS_INIT` 全部是 `POST_KERNEL` 加 `APP_INIT_PRIO_*`，单层按优先级排序即可等价。`ZEPL_INIT_DEFINE` 在 Zephyr 上直通；其他 port 提供一张按 `prio` 升序执行的初始化表，以及 `zepl_start()` 作为启动入口。`APP_INIT_PRIO_*` 常量名不变。

### 4.9 测试层

分两步。第一步在 S1 就引入 `tests/compat/zepl_test.h`：它在 Zephyr 上只包含 `<zephyr/ztest.h>`，新建的 `tests/osal/` 从一开始就用它。S3 的 2f 波把测试里的内核调用改为 OSAL 名，并把 39 处 `#include <zephyr/ztest.h>` 换成 `#include <zepl_test.h>`。`tests/compat/` 不属于中立集，所以 2f 之后 `tests/` 里不再出现 Zephyr 头，边界脚本的 `--goal` 才可达。第二步在 S4：`tests/compat/` 提供非 Zephyr 平台上的兼容实现，覆盖测试用到的 `ZTEST`、`ZTEST_SUITE`、`zassert_*`、`ztest_wait_*`，让同一套测试源码可以在每个 port 上运行。

### 4.10 构建层

Zephyr 构建保持现状。非 Zephyr 平台把 Zeplod 构建为库，做法是把各模块 CMakeLists 的目标名参数化：用变量 `ZEPLOD_LIB_TARGET` 代替写死的 `app`，默认值仍为 `app`。条件编译依赖的 `CONFIG_*` 由配置生成步骤导出为 CMake 变量。每个平台一个 `ports/<rtos>/CMakeLists.txt`，负责引入内核源码、编译 Zeplod 库、链接测试或应用。

### 4.11 平台服务缝

S6 按需提供，S3 的 2e 波只定义钩子并保留 Zephyr 实现。

**表 12　平台服务钩子**

| 服务 | 钩子 | Zephyr 实现 |
| --- | --- | --- |
| 控制台输出 | `zepl_platform_console_vprintf(fmt, ap)` | printk 或 RTT；用 vprintf 类钩子承载 `sys_log.c`、`sys_memory.c`、`app_main.c` 的格式化输出 |
| 键值存储 | init、save、load 三个函数 | settings 子系统 |
| 重启 | `zepl_platform_reboot(zepl_reboot_type_t type)` | `sys_reboot`（区分 `ZEPL_REBOOT_WARM` 与 `ZEPL_REBOOT_COLD`） |
| 镜像确认 | `zepl_platform_boot_confirm()` | `boot_write_img_confirmed`，调用方是 `ota_module.c` |
| 请求升级 | `zepl_platform_boot_request_upgrade(test_only)` | `boot_request_upgrade`，调用方是 `ota_module.c` |
| 硬件看门狗 | install、feed 两个函数 | wdt 驱动 |
| 故障钩子 | `zepl_fault_dump_record()` 的调用点 | HardFault 处理中调用 |
| shell | 命令注册宏与打印接口 | Zephyr shell；其他平台用最小控制台 |

### 4.12 候选方案比较

抽象 API 的选型有四个候选，见表 13。

**表 13　抽象 API 候选**

| 方案 | 结论 | 理由 |
| --- | --- | --- |
| A 自有 `zepl_os_*`，每个 RTOS 原生 port | 推荐 | 接口面按实际使用裁剪；Zephyr 可零开销直通；不依赖第三方适配层的完整度 |
| B 直接以 CMSIS-RTOS2 为公共 API | 排除 | 没有 slab、原子、自旋锁、延迟工作；Zephyr 的 CMSIS 兼容层是功能子集，官方文档列有不支持项；RTX5 与 NuttX 的 join 无超时 |
| C 自有 API，但只做一个 CMSIS-RTOS2 port | 排除 | ThreadX 官方兼容层只有 FreeRTOS、OSEK、POSIX；NuttX 未查到官方适配层 |
| D 纯宏别名，不做函数层 | 排除 | 无法表达 join 包装、队列等待等语义差异，也无法给出统一的上下文约束 |

方案 C 可以在 S5b 作为 RTX5 的低成本实现手段复用，届时再评估。

其余取舍各有两个候选，推荐项与理由如下。

- **Zephyr port 的形态**：别名加 inline 直通（推荐）；另一种是所有 port 统一使用包装结构体，会让 Zephyr 上的公共结构体布局改变，违背 G2。
- **非 Zephyr 的配置入口**：Kconfig 加 kconfiglib（推荐）；另一种是手写 `zepl_config.h`，要维护 206 个符号的第二份默认值。
- **测试策略**：ztest 兼容运行器加测试改用 OSAL 名（推荐）；另一种是把测试整体改写为 Unity，要重写 41 个文件，且与 Zephyr 上的 twister 流程脱节。
- **栈宏**：保留两套宏（推荐）；另一种是统一为一套，会改变 `ipc_service_t` 在 Zephyr 上的布局（D12）。
- **白名单粒度**：文件级并拆分混合文件（推荐）；另一种是允许段级登记，门禁无法自动判定（D13）。

## 5. 风险与边界排查

**表 14　风险与缓解**

| 编号 | 风险 | 影响 | 缓解 |
| --- | --- | --- | --- |
| R1 | 迁移中引入行为漂移 | Zephyr 回归 | Zephyr port 直通；按原语族分波机械替换；每波跑 CI 的 native_sim 矩阵；对比 `--size` 基线 |
| R2 | 公共头类型改名破坏已发布契约 | 应用编译失败 | Zephyr 上全部是类型别名，布局与源码兼容性不变；不升 `@version` |
| R3 | join 包装在无 join 的 RTOS 上语义不等价 | 生命周期契约失效 | A2 在 S2 先验证；S4 在第二个 RTOS 上重跑事件与 IPC 生命周期测试套 |
| R4 | join 返回后被 join 线程仍短暂使用栈或控制块 | 重建线程时损坏栈 | A8 在 S2 用「join 后立即重建，循环 1000 次」验证；不成立则停手修订方案 |
| R5 | 定时器回调上下文差异、单核忙等/纯 yield 饥饿与模拟 ISR 测试失效 | 隐蔽死锁、活锁、误走加锁路径或测试用例假通过/假失败 | 契约统一按非阻塞（禁锁/禁阻塞）与 T/I 安全 `_from_isr` 口径；`event_publish_from_isr` 直调 `event_queue_enqueue_isr`；`event_timer.c:457-460,657-660` 与 `event_queue.c:97-99` 在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` 时改用 `zepl_os_thread_sleep(ZEPL_OS_MS(1))` 退避（等价约 100 ms 上限）；4 处模拟 ISR 测试中 `test_event_priority.c:87` 改调 `event_queue_enqueue_isr`、`:643,703` 改周期模式，`test_data_bus.c:193,992` 在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` 下改调内部 `data_bus_publish_isr_internal` |
| R17 | 持锁未解锁直接 `memset` 或未 `deinit` 即二次 `init` | FreeRTOS TCB `uxMutexesHeld` 损坏、RT-Thread 内核对象链表损坏 | 废弃零初始化锁探测；仅将单锁的 `g_sys_log.lock`、`g_wdt.lock` 移出 `memset` 范围改用静态 `ZEPL_OS_MUTEX_DEFINE` 并规范 unlock；`sys_memory.c` 保持 `pools[i].lock` 与 `tracker.lock` 连续有序布局以维护 `lock_order` 同层地址单调性，另增静态 `ZEPL_OS_MUTEX_DEFINE(g_sys_mem_init_lock)` 串行 `sys_mem_init`，并在重复 `init` `quiesce` 校验后规范 `unlock` 再对已初始化锁调 `zepl_os_mutex_deinit()` 后 `memset`；在 S3 2b/2d 补齐全仓 7+ 处模块/服务的 `zepl_os_*_deinit()` 或首次一次性初始化改造 |
| R6 | 优先级映射错误导致线程相对次序变化 | 实时性变化 | port 集中映射并加静态断言；一致性用例校验相对次序 |
| R7 | FreeRTOS 的临界区只屏蔽部分中断 | 与更高优先级 ISR 共享的数据失去保护 | 移植指南写明屏蔽范围；data_bus 的 ISR 共享锁列为各 port 的重点评审项 |
| R8 | tick 分辨率差异，或非零超时被取整为 0 | 超时类测试失败，7 处 1 ms 休眠退化为忙等 | 取整规则写入 §4.4 的通用约定；A5 在 S2 验证 |
| R9 | 配置双轨产生两份默认值 | 文档与实现漂移 | Kconfig 全平台单一来源（D2） |
| R10 | 多 port 带来维护负担 | 长期成本上升 | OSAL 接口面以 §2.2 为限；边界脚本防止回潮；未接入产品的 port 不进必做区 |
| R11 | S3 触及约 130 个文件，范围失控 | 半途而废 | 边界脚本只许减不许增；每波独立可验收、单独提交，以便回退 |
| R12 | 抽象的接口形态在迁移完成后才发现不适用 | 大面积返工 | 第二个 RTOS 的 OSAL 薄片前移到 S2；A2、A4、A5、A7、A8 不通过，不进入 S3 |
| R13 | 存量问题被顺手修改 | 回归难以定位 | 伪 CONFIG 宏等 4 项只登记；迁移脚本与其他修改分开提交 |
| R14 | qemu_riscv32 门禁不在 CI 内 | Windows 路径的回归发现滞后 | 降为阶段节点门禁，在本地运行并留存证据（D14） |
| R15 | 边界脚本的规则漏掉某些 Zephyr 符号 | 中立集提前「达标」，残留依赖被带到其他 RTOS | 规则覆盖全部 `k_` 前缀；`--audit` 模式要求每个命中的不同符号都登记了映射，漏网的符号直接报错，不再靠评审逐轮寻找；映射表初值来自主控的原型结果 |
| R16 | 测试源码直接包含 `<zephyr/ztest.h>` | `tests/` 的边界目标不可达 | 2f 波改用 `zepl_test.h` 包装，见 §4.9 |

资源预算方面：Zephyr 路径不新增 RAM、ROM 与调用开销；其他 port 的额外开销来自 join 包装（每线程一个信号量）、`wait_data` 的内置二值信号量与公共 slab，数值在 S2 实测后写入移植指南，此处不估算。

回退路径：S0 到 S2 只新增文件，唯一的例外是 OSAL-011 在根 CMakeLists 与 Kconfig 里的几行登记，直接 revert 即可。S3 每波一个提交，任一波出问题单独 revert 该波。S4 之后的接入以目录隔离，删除目录即可。

## 6. 阶段计划

阶段先后与依赖如下。FreeRTOS 的 OSAL 薄片（S2）排在框架迁移（S3）之前：先用能力缺口最大的目标 port 验证接口形态，再动约 130 个文件；框架跑通 FreeRTOS（S4）后再执行 S5a（RT-Thread 适配与 G3 复验）；ThreadX、CMSIS-RTX5 与 NuttX 归入 S5b 暂缓。

```text
S0 护栏与基线 ─► S1 OSAL + Zephyr port ─► S2 FreeRTOS 薄片 ─► S3 框架迁移 ─► S4 FreeRTOS 全框架 ─► S5a RT-Thread 全框架（G3 复验）
 基线            只新增，不改框架          验证抽象            Zephyr 零回归  验证 G3、G4          本次路线图必做；S5b（ThreadX 等暂缓）/ S6 按需
```

### S0 护栏与基线

目标是把「耦合有多少、在哪里」变成可自动核对的数字，并让冻结基线进入版本控制，再动框架代码。

| 编号 | 工作项 | 交付 |
| --- | --- | --- |
| OSAL-001 | 边界检查脚本 | `scripts/check_osal_boundary.py` 与基线文件；`--ratchet` 模式只许减不许增，`--goal` 模式要求中立集为 0，`--audit` 模式要求每个命中的不同符号都登记了映射（OSAL 名、钩子或例外），否则报错；判定规则与豁免清单见本节下文 |
| OSAL-002 | 规模基线 | `scripts/size_baseline.py`：构建后取 `--size` 各项与函数数量，写出基线文件。快照覆盖 native_sim、qemu_riscv32、nucleo_f767zi；进入 G2 对比的是 nucleo_f767zi 的默认应用。芯片 SRAM 合计 512 KB（DTCM 128 KB，默认链接区 sram0 为 384 KB），默认配置可直接编过，不改应用默认配置 |
| OSAL-003 | 冻结基线入库 | 把冻结后的设计稿发布为 `docs/zh-CN/20-架构设计/28-*.md` 与英文版，登记文档索引、代码文档映射与 `BILINGUAL_MAPPING` |

边界脚本按下列九类规则判定。`--ratchet` 模式对原文计数，注释里的命中也计入基线；`--goal` 模式先去掉注释与字符串字面量再匹配，否则注释里出现的 `CONFIG_APPLICATION_INIT` 之类会让目标不可达。基线按文件、按类别记录，误命中只会让计数偏高，不会漏报。

- Zephyr 头文件：行内出现 `#include <zephyr/`。
- 内核符号：任何以 `k_` 开头的标识符，以及 `irq_lock`、`irq_unlock`。仓库内没有 Zeplod 自有的 `k_` 前缀标识符，所以这条规则覆盖全部 `k_*` 函数、类型与宏，不会漏掉 `k_cycle_get_64` 这类低频符号。
- Zephyr 时间与字节序函数：以 `sys_timepoint_`、`sys_clock_`、`sys_get_le`、`sys_put_le` 开头，共 8 种。
- Zephyr 类型：`atomic_t`、`atomic_val_t`、`struct device`。
- Zephyr 宏：以 `K_` 开头的大写标识符，以及 `SYS_INIT`、`IS_ENABLED(`、`BUILD_ASSERT`、`__ASSERT`、`__ASSERT_NO_MSG`、`ARG_UNUSED`、`CONTAINER_OF`、`ARRAY_SIZE`、`__aligned`、`__noinit`、`ATOMIC_INIT`、`MIN(`、`MAX(`、`BIT(`、`SYS_REBOOT_*`、`BOOT_UPGRADE_*`、`WDT_FLAG_RESET_SOC`、`WDT_OPT_NONE`。
- 日志：以 `LOG_` 开头的标识符，含 `LOG_MODULE_REGISTER`、`LOG_MODULE_DECLARE` 与 `LOG_LEVEL_*` 常量。
- 原子调用：以 `atomic_` 开头的函数调用。
- 子系统：以 `shell_`、`SHELL_`、`DT_`、`DEVICE_DT_`、`settings_`、`boot_`、`mgmt_`、`img_mgmt_`、`net_`、`wifi_`、`pm_device_`、`flash_`、`SEGGER_RTT_` 开头，或为 `sys_reboot`、`printk(`、`wdt_install_timeout`、`wdt_setup`、`wdt_feed`、`device_is_ready`。`uart_`、`gpio_`、`wdt_` 三个前缀与 Zeplod 自有命名大量重叠（如 `uart_rx_thread`、`gpio_passed`、`wdt_lock`），不做前缀匹配：UART 与 GPIO 驱动只出现在两个白名单示例文件里，由白名单覆盖；看门狗按上面显式函数名匹配。其他前缀若发现同类重叠，在脚本配置里登记 Zeplod 自有标识符作为例外。已知的一处是测试里的自有标识符 `boot_name`（`tests/test_state_machine.c`）。
- Zephyr 自带配置：`CONFIG_` 符号既不在 Zeplod 自有符号清单内，也不在豁免清单内。自有符号清单由仓库内的 Kconfig 文件导出，各 port 的 Kconfig 片段用同名符号提供的平台参数也计入；豁免清单放在脚本配置里，初始只含 §2.6 的 6 个伪 CONFIG 宏，见 D15。

映射审计针对的是前三轮评审反复出现的问题：靠枚举前缀识别 Zephyr 符号，每轮都能再找到一处没枚举到的。主控已在 main@c033b72 上用只读原型跑过这套规则（不含审计），脚本保存在同目录的 `2026-12-06-osal-boundary-prototype.py`，只读，可在仓库根直接执行。v3.5 补齐 `__ASSERT_NO_MSG`、`SYS_REBOOT_*`、`BOOT_UPGRADE_*`、`WDT_FLAG_RESET_SOC`、`WDT_OPT_NONE` 与 `device_is_ready` 后实测：去掉注释与字符串后，中立集（164 个 C/H 文件）内不同符号的个数是：头文件 21、内核 65、时间与字节序函数 8、类型 3、宏 37、日志 7、原子 9、子系统 23、Zephyr 自带配置 9。映射表的初值就取这份清单。

完成判据：脚本输出基线；文档门禁与其余现有门禁全部保持通过；未改任何 C/H 文件。

### S1 OSAL 内核层与 Zephyr port

目标是先立起接口与一致性测试，此时框架代码一行不改。

| 编号 | 工作项 | 交付 |
| --- | --- | --- |
| OSAL-010 | 公共头 | §4.4 全部头文件，中文 Doxygen（含 `zepl_os_thread_id_t`、`deinit`、`ZEPL_OS_TIMER_RUNS_IN_ISR` 与标准 errno 兜底） |
| OSAL-011 | Zephyr port 与构建接入 | `src/osal/`、`ZEPL_OS_PORT` 选择（默认 zephyr）、根 CMake 与 Kconfig 登记 |
| OSAL-012 | 一致性测试 | `tests/osal/`，每个原语至少一个契约用例，先在 Zephyr 上通过；同时引入 `tests/compat/zepl_test.h`，使新增的测试文件不直接包含 Zephyr 头 |
| OSAL-013 | 移植指南初稿 | 64+5 接口清单与 11 步移植指南初稿见本节「移植指南初稿」。FreeRTOS 与 RT-Thread 写配置和差异；ThreadX 只标注暂缓 |

完成判据：native_sim、qemu_riscv32、ARM 交叉构建全部通过；一致性测试通过；Doxygen 零新增告警；边界脚本基线不变。

### S2 FreeRTOS OSAL 薄片

目标是在动框架代码之前，用缺原生能力最多的 FreeRTOS port 检验 §4.4 的接口形态是否成立（见 D1）。

| 编号 | 工作项 | 交付 |
| --- | --- | --- |
| OSAL-020 | FreeRTOS port 类型头与内核函数 | `src/osal/port/freertos/` 与 port 类型头，实现 64 个函数（表 5–10）；缺原生能力的（join 包装、slab、初始化表、ISR 判定与位操作原子兜底）接 `src/osal/common/` |
| OSAL-021 | 一致性测试在 FreeRTOS 上通过 | 复用 `tests/osal/`，补「join 后立即重建」「挂起创建后设名再启动」「wait_data」「1 ms 休眠」「优先级相对次序」「`_from_isr` 在定时器线程回调安全调用」「全部 5 类 `deinit` 对全零对象幂等及 `deinit` 后可重建」用例；验证 A2、A4、A5、A7、A8。另把 `src/osal/common/` 的二值通知版消息队列、公共 slab 与 join 包装在 Zephyr 上作为对照实现编译，跑同一套一致性测试；对照实现只在测试构建里编译，不进产品构建；它使用独立的类型头（消息队列带内置二值通知信号量、线程控制块带退出信号量），只在测试构建里通过 include 路径切换生效 |
| OSAL-022 | 最小构建入口 | `ports/freertos/` 只编译 OSAL 与一致性测试（POSIX / MSVC-MinGW 主机仿真）；配置用手工写的最小配置头（核对 `configSUPPORT_STATIC_ALLOCATION=1`、`configUSE_MUTEXES=1`、`configUSE_TIMERS=1`、`configTIMER_TASK_PRIORITY` 等），不涉及框架与 Kconfig |

完成判据：FreeRTOS 上一致性测试全部通过，A2、A4、A5、A7、A8 都有实测记录。任一假设不成立时停手修订本稿，不进入 S3。

### S3 框架迁移

目标是中立集清零，同时 Zephyr 行为零变化。分六波，每波按原语族做全局机械替换，由迁移脚本按显式映射表执行。每波的精确文件清单由边界脚本的基线文件导出，冻结后写入各施工包。

| 波次 | 范围 | 主要替换与显式整改 |
| --- | --- | --- |
| 2a | 基础宏层 | `IS_ENABLED`、`ARG_UNUSED`、`ARRAY_SIZE`、`CONTAINER_OF`、`MIN`、`MAX`、`BIT`、`__aligned`（`event_system.c:33`/`sys_timer.c:132` 改 `ZEPL_OS_ALIGNED(_Alignof(...))`）、`__noinit`（移除 `sys_fault_dump.c:19` 的 `<zephyr/linker/sections.h>`）、`ATOMIC_INIT`、`BUILD_ASSERT`、`__ASSERT`、`__ASSERT_NO_MSG`、`LOG_*` 与 `LOG_MODULE_*`、`SYS_INIT`、字节序函数、Zephyr 自带的 `CONFIG_*` |
| 2b | 同步与原子 | mutex、sem、spinlock、`irq_lock`、`atomic_*`；仅将单锁 `sys_log.lock`/`g_wdt.lock` 移出 `memset` 结构体改用静态 `ZEPL_OS_MUTEX_DEFINE` 并规范 unlock；`sys_memory.c` 保持 `pools[i].lock` 与 `tracker.lock` 连续有序布局以维持同层锁序地址单调性，新增静态 `ZEPL_OS_MUTEX_DEFINE(g_sys_mem_init_lock)` 串行 `sys_mem_init`，`mem_reinit_try_quiesce` 校验后规范 `unlock` 并对已初始化锁调 `zepl_os_mutex_deinit()` 再 `memset`；全仓补齐 `deinit` 或一次性初始化：`ipc_service_lifecycle.c:93-125`、`ipc_pending_table.c:57`（init 时初始化，分配时只 `sem_reset`）、`event_dispatcher.c:359,421,609-641`、`event_system_lifecycle.c:166,174,426-494`、`event_queue.c:540,1061-1105`、`data_bus.c:158,162,190-280`、`module_manager_lifecycle.c:31-32,223-293`、`sys_timer.c:204-205,227,254,346-347`、`sys_watchdog.c:111,233,253`；`data_bus_ready_signal`（`data_bus_ready.c:129`）改用 T/I 安全 `zepl_os_sem_give_from_isr` |
| 2c | 时间与内存 | uptime、sleep、timepoint、cycle、busy_wait；slab、heap（`zepl_os_slab_free(s, block)`） |
| 2d | 线程、队列、定时器 | thread（区分 `zepl_os_thread_t` 与 `zepl_os_thread_id_t`，含 `zepl_os_thread_deinit` 及 `lock_order.c`/`event_sticky.c` 切换）、msgq（含 `k_poll`、`purge`、`deinit`）、timer（含 `deinit`）、延迟工作；`event_queue.h` 导出 `event_queue_enqueue_isr` 供 `event_publish_common(..., from_isr=true)` 直调；`event_timer.c:457-460,657-660` 与 `event_queue.c:97-99` 在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` 时改用 `zepl_os_thread_sleep(ZEPL_OS_MS(1))` 退避（约 100 ms 上限）；`sys_watchdog.c:309` 栈宏交叉修正为 `ZEPL_OS_KSTACK_SIZEOF`；`sys_timer.c:132` `g_expire_q_buf`、`event_system.c:33` 与 `ipc_service.h:202-206` 改用 `ZEPL_OS_MSGQ_STORAGE_SIZE`，`sys_timer.c:774` 改用 `zepl_os_msgq_put_from_isr`，`event_queue_init` 内部按 `ZEPL_OS_MSGQ_STORAGE_SIZE(sizeof(event_t), capacity)` 传 `storage_size`；`sys_timer.c:204-205,227,254,346-347` 重置前调 `deinit`（槽位复用只 `sem_reset`） |
| 2e | 公共头与配置层 | `include/zeplod/**` 去 Zephyr 头（含 `sys_watchdog.h:154,161,168` 3 处 `k_tid_t` 与 `ipc_service.h:135,162,178` 3 处 `struct k_thread*` 改用 `zepl_os_thread_id_t`）；`app_config.h` 改走 `zepl_os_cfg.h`；6 个混合文件拆分（`sys_watchdog.c:39-41` 的 `WDT_OPT_NONE` 随硬件路径一并拆入 `sys_watchdog_zephyr.c`）；白名单按文件登记；移除 `sys_log.c:19` 未使用的 `<zephyr/logging/log_ctrl.h>` |
| 2f | 测试迁移 | `tests/` 改用 OSAL 名与 `zepl_test.h`，`tests/ztest_sync.h` 基于 OSAL 重写；4 处模拟 ISR 测试：`test_event_priority.c:87` 改调 `event_queue_enqueue_isr`、`:643,703` 改周期模式；`test_data_bus.c:193,992` 在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 1` 时保持调 `data_bus_publish`，在 `== 0` 时改调 `data_bus_channel.h` 内部 `data_bus_publish_isr_internal`；`test_event_sticky.c:446` 走 `event_publish_from_isr` |

每波完成判据：CI（或本地对齐脚本）的 native_sim 矩阵全绿；asan/ubsan、twister、ARM 交叉构建全绿；文档门禁与 `git diff --check` 通过；边界脚本中该波的类别计数归零；对默认应用在 nucleo_f767zi 上的 `--size` 与函数数量做对比，满足 G2 的阈值。

S3 整体完成判据：`python scripts/check_osal_boundary.py --goal` 退出码为 0；Doxygen 零新增告警；在本地 Windows 上跑一次 qemu_riscv32 全矩阵并留存证据（D14）。

S3 收尾需要更新 `AGENTS.md` 的两条规则：第 5 节的 include 顺序，第 8 节的「使用 `SYS_INIT` 注册」改为 `ZEPL_INIT_DEFINE`。这是事实源的受控变更，须 Owner 批准后执行。

### S4 框架跑上 FreeRTOS

目标是用同一套框架测试证明「新增 RTOS 不改框架代码」（G3），并把配置、构建、测试运行器三项通用设施做出来。

| 编号 | 工作项 | 交付 |
| --- | --- | --- |
| OSAL-030 | 配置生成原型 | 验证 A3：kconfiglib 解析 Zeplod Kconfig 并生成 `zepl_autoconf.h`；Kconfig 对 Zephyr 符号的引用改为端口条件或 port 能力符号 |
| OSAL-031 | 库化构建 | 模块 CMakeLists 目标名参数化；`ports/freertos/CMakeLists.txt` 扩展为编译完整框架 |
| OSAL-032 | 测试兼容实现 | `zepl_test.h` 在非 Zephyr 平台上的实现 `tests/compat/` |
| OSAL-033 | 验证与 CI 预备 | 在 FreeRTOS 主机仿真（POSIX / MSVC-MinGW）跑通一致性测试与框架测试套；本地全量通过后，修改 `.github/workflows/ci.yml` 须另行向 Owner 请示（D8） |
| OSAL-034 | 移植指南 | 按下面的工作清单写成可操作章节，附 FreeRTOS 已知差异表（定时器任务上下文、临界区屏蔽深度、bit 原子实现）与 S2 实测的额外开销 |

完成判据：一致性测试与框架测试套在 FreeRTOS 上通过；框架测试套逐用例与 Zephyr 的结果对账，差异都有解释；G3 成立。

### S5 扩展 RTOS 矩阵（S5a 必做 / S5b 暂缓）

- **S5a：RT-Thread 全框架接入（纳入本次路线图）**。范围是 `src/osal/port/rtthread/`、`ports/rtthread/`（含一致性测试 + 完整框架构建 + 移植指南差异表，覆盖 `rt_*_detach`、二值通知 `wait_data`、`rt_mq` 每消息头尺寸、硬/软定时器选择及 `RT_USING_TIMER_SOFT` 配置约定），并按 G3 复验相对 S3 结束点框架源码零改动。
- **S5b：其余 RTOS（暂缓，不排期）**。**ThreadX 按 Owner 明确决策暂缓，不实施**；CMSIS-RTX5、NuttX 同样按需触发、不排期。表 15 保留各 RTOS 技术对照基线。

**表 15　各 RTOS 的移植要点**

| RTOS | 路线图状态 | 相对难度 | 需要公共实现兜底的能力 | 可借用的原生设施与关键配置 | 主机验证 |
| --- | --- | --- | --- | --- | --- |
| FreeRTOS | 本次必做（S2+S4） | 高 | join、slab、延迟工作、ISR 判定、初始化表、bit 级原子 CAS 循环 | `xQueuePeek`、`xQueueReset`、`atomic.h`；须开 `configSUPPORT_STATIC_ALLOCATION=1`、`configUSE_MUTEXES=1`、`configUSE_TIMERS=1`、建议 `configTIMER_TASK_PRIORITY` 高于业务线程（`ZEPL_OS_TIMER_RUNS_IN_ISR==0` 下短睡退避兜底） | POSIX 与 MSVC-MinGW port |
| RT-Thread | 本次必做（S5a） | 低 | join、二值通知版 `wait_data`、初始化表（或改用 `INIT_xxx_EXPORT`） | Kconfig、`rt_mp`、`rtatomic.h`、`rt_workqueue`、finsh、ulog；须配 `rt_*_detach` 与 `RT_USING_TIMER_SOFT` 口径 | simulator 与 QEMU BSP，utest |
| NuttX | 暂缓（S5b） | 中 | join 超时、队列清空、二值通知 `wait_data`、初始化表 | Kconfig、`atomic_*`、mempool、`work_queue`、NSH | `sim` 板 |
| CMSIS-RTX5 | 暂缓（S5b） | 中高 | join 超时、原子、ISR 判定、关中断、延迟工作、初始化表 | 静态对象属性块、`osMemoryPool` | 未核实 |
| ThreadX | **暂缓，不排期** | 高 | join、二值通知 `wait_data`、延迟工作、原子、ISR 判定、初始化表；消息超过 64 字节时队列也要自实现 | 静态创建、`tx_block_pool`、`tx_queue_flush` | Linux port |

### S6 平台服务对齐

按需触发。对已接入的 RTOS（FreeRTOS / RT-Thread），按产品需要补齐 §4.11 的平台服务，以及网络后端与 OTA 传输。

### 移植工作清单

适配一个新 RTOS 需要做的事情共 11 步。下面先保留骨架，再给出 OSAL-013 的移植指南初稿。

1. 固定内核版本与来源，确认许可证。
2. 提供 port 类型头：对象类型（含 `zepl_os_thread_id_t`）、栈类型、超时类型、存储大小宏（含 RT-Thread 消息头开销）与标准 errno 兜底。
3. 实现 64 个内核函数（表 5–10，含 `deinit` 与 `thread_get_id`）；缺原生能力的用 `src/osal/common/` 兜底。
4. 做优先级映射，并核对内核配置：静态分配、优先级继承、tick 率、堆与栈大小、定时器上下文与任务优先级。
5. 提供 port 的 Kconfig 片段，声明 `ZEPL_OS_HAS_*` 与 `ZEPL_OS_TIMER_RUNS_IN_ISR` 能力符号。
6. 提供初始化表与 `zepl_start()`，接入内核的启动入口。
7. 接入配置生成，提供内核自身的配置头模板。
8. 提供日志输出钩子，并保证它可在 ISR 内调用。
9. 提供构建入口与工具链文件。
10. 跑通一致性测试，再跑通框架测试套。
11. 按需补板级服务（控制台、键值存储、看门狗、故障钩子、重启），写该 RTOS 的已知差异表，按需接入 CI。

### 移植指南初稿

本节是 OSAL-013 的初稿，把上面 11 步写成可执行说明。实施对象是 FreeRTOS（S2、S4）和 RT-Thread（S5a）。ThreadX 按 Owner 决策暂缓、不排期：每步只标注差异，不给出实施步骤，也不新增 `ports/threadx/`。

版本与许可证以 §3.1 表 4 为准：FreeRTOS-Kernel V11.3.3（MIT）、RT-Thread v5.3.0（Apache-2.0）。只使用这两个官方 tag。ThreadX 6.5.2（MIT）仅作备忘。

#### 接口清单

下表把 §4.4 表 5 至表 11 里的函数逐条列出。前 64 个是内核函数，后 5 个是可选延迟工作，不计入 64。宏（栈、静态对象、配置、日志、断言、工具宏）仍以表 5 至表 10 为准，不重复计数。

| 序号 | 函数 | 头文件 | 上下文 | 组别 |
| --- | --- | --- | --- | --- |
| 1 | `zepl_os_thread_create` | `zepl_os_thread.h` | T | 内核 |
| 2 | `zepl_os_thread_start` | `zepl_os_thread.h` | T | 内核 |
| 3 | `zepl_os_thread_join` | `zepl_os_thread.h` | T | 内核 |
| 4 | `zepl_os_thread_deinit` | `zepl_os_thread.h` | T | 内核 |
| 5 | `zepl_os_thread_get_id` | `zepl_os_thread.h` | T | 内核 |
| 6 | `zepl_os_thread_self` | `zepl_os_thread.h` | T | 内核 |
| 7 | `zepl_os_thread_set_name` | `zepl_os_thread.h` | T | 内核 |
| 8 | `zepl_os_thread_yield` | `zepl_os_thread.h` | T | 内核 |
| 9 | `zepl_os_thread_sleep` | `zepl_os_thread.h` | T | 内核 |
| 10 | `zepl_os_mutex_init` | `zepl_os_sync.h` | T | 内核 |
| 11 | `zepl_os_mutex_deinit` | `zepl_os_sync.h` | T | 内核 |
| 12 | `zepl_os_mutex_lock` | `zepl_os_sync.h` | T | 内核 |
| 13 | `zepl_os_mutex_unlock` | `zepl_os_sync.h` | T | 内核 |
| 14 | `zepl_os_sem_init` | `zepl_os_sync.h` | T | 内核 |
| 15 | `zepl_os_sem_deinit` | `zepl_os_sync.h` | T | 内核 |
| 16 | `zepl_os_sem_give` | `zepl_os_sync.h` | T | 内核 |
| 17 | `zepl_os_sem_give_from_isr` | `zepl_os_sync.h` | T/I | 内核 |
| 18 | `zepl_os_sem_take` | `zepl_os_sync.h` | T | 内核 |
| 19 | `zepl_os_sem_reset` | `zepl_os_sync.h` | T | 内核 |
| 20 | `zepl_os_spin_lock` | `zepl_os_sync.h` | T/I | 内核 |
| 21 | `zepl_os_spin_unlock` | `zepl_os_sync.h` | T/I | 内核 |
| 22 | `zepl_os_irq_lock` | `zepl_os_sync.h` | T/I | 内核 |
| 23 | `zepl_os_irq_unlock` | `zepl_os_sync.h` | T/I | 内核 |
| 24 | `zepl_os_msgq_init` | `zepl_os_msgq.h` | T | 内核 |
| 25 | `zepl_os_msgq_deinit` | `zepl_os_msgq.h` | T | 内核 |
| 26 | `zepl_os_msgq_put` | `zepl_os_msgq.h` | T | 内核 |
| 27 | `zepl_os_msgq_put_from_isr` | `zepl_os_msgq.h` | T/I | 内核 |
| 28 | `zepl_os_msgq_get` | `zepl_os_msgq.h` | T | 内核 |
| 29 | `zepl_os_msgq_purge` | `zepl_os_msgq.h` | T | 内核 |
| 30 | `zepl_os_msgq_num_used_get` | `zepl_os_msgq.h` | T/I | 内核 |
| 31 | `zepl_os_msgq_get_attrs` | `zepl_os_msgq.h` | T/I | 内核 |
| 32 | `zepl_os_msgq_wait_data` | `zepl_os_msgq.h` | T | 内核 |
| 33 | `zepl_os_slab_alloc` | `zepl_os_mem.h` | T/I | 内核 |
| 34 | `zepl_os_slab_free` | `zepl_os_mem.h` | T/I | 内核 |
| 35 | `zepl_os_slab_num_used_get` | `zepl_os_mem.h` | T | 内核 |
| 36 | `zepl_os_slab_num_free_get` | `zepl_os_mem.h` | T | 内核 |
| 37 | `zepl_os_heap_alloc` | `zepl_os_mem.h` | T | 内核 |
| 38 | `zepl_os_heap_free` | `zepl_os_mem.h` | T | 内核 |
| 39 | `zepl_os_timer_init` | `zepl_os_timer.h` | T | 内核 |
| 40 | `zepl_os_timer_deinit` | `zepl_os_timer.h` | T | 内核 |
| 41 | `zepl_os_timer_start` | `zepl_os_timer.h` | T | 内核 |
| 42 | `zepl_os_timer_stop` | `zepl_os_timer.h` | T | 内核 |
| 43 | `zepl_os_uptime_get` | `zepl_os_time.h` | T/I | 内核 |
| 44 | `zepl_os_uptime_get_32` | `zepl_os_time.h` | T/I | 内核 |
| 45 | `zepl_os_deadline_calc` | `zepl_os_time.h` | T | 内核 |
| 46 | `zepl_os_deadline_timeout` | `zepl_os_time.h` | T | 内核 |
| 47 | `zepl_os_deadline_expired` | `zepl_os_time.h` | T | 内核 |
| 48 | `zepl_os_cycle_get_64` | `zepl_os_time.h` | 可选 | 内核，由 `ZEPL_OS_HAS_CYCLE64` 门控 |
| 49 | `zepl_os_hw_cycles_per_sec` | `zepl_os_time.h` | 可选 | 内核，由 `ZEPL_OS_HAS_CYCLE64` 门控 |
| 50 | `zepl_os_busy_wait` | `zepl_os_time.h` | 可选 | 内核，由 `ZEPL_OS_HAS_BUSY_WAIT` 门控 |
| 51 | `zepl_os_atomic_get` | `zepl_os_atomic.h` | T/I | 内核 |
| 52 | `zepl_os_atomic_set` | `zepl_os_atomic.h` | T/I | 内核 |
| 53 | `zepl_os_atomic_inc` | `zepl_os_atomic.h` | T/I | 内核 |
| 54 | `zepl_os_atomic_dec` | `zepl_os_atomic.h` | T/I | 内核 |
| 55 | `zepl_os_atomic_add` | `zepl_os_atomic.h` | T/I | 内核 |
| 56 | `zepl_os_atomic_clear` | `zepl_os_atomic.h` | T/I | 内核 |
| 57 | `zepl_os_atomic_cas` | `zepl_os_atomic.h` | T/I | 内核 |
| 58 | `zepl_os_atomic_test_and_set_bit` | `zepl_os_atomic.h` | T/I | 内核 |
| 59 | `zepl_os_atomic_clear_bit` | `zepl_os_atomic.h` | T/I | 内核 |
| 60 | `zepl_os_is_in_isr` | `zepl_os_isr.h` | T/I | 内核 |
| 61 | `zepl_os_get_le16` | `zepl_os_util.h` | — | 内核 |
| 62 | `zepl_os_get_le32` | `zepl_os_util.h` | — | 内核 |
| 63 | `zepl_os_put_le16` | `zepl_os_util.h` | — | 内核 |
| 64 | `zepl_os_put_le32` | `zepl_os_util.h` | — | 内核 |
| 65 | `zepl_os_workq_start` | `zepl_os_dwork.h` | T | 可选，不计入 64 |
| 66 | `zepl_os_dwork_init` | `zepl_os_dwork.h` | T | 可选，不计入 64 |
| 67 | `zepl_os_dwork_schedule` | `zepl_os_dwork.h` | T | 可选，不计入 64 |
| 68 | `zepl_os_dwork_reschedule` | `zepl_os_dwork.h` | T | 可选，不计入 64 |
| 69 | `zepl_os_dwork_cancel_sync` | `zepl_os_dwork.h` | T | 可选，不计入 64 |

#### 十一步说明

1. 固定内核版本与来源，并确认许可证。FreeRTOS 使用 FreeRTOS-Kernel V11.3.3，RT-Thread 使用 v5.3.0，来源是 §3.3 的官方仓库对应 tag。许可证分别是 MIT 与 Apache-2.0。移植目录保留内核自己的 SPDX，不把 Zephyr 的许可证头套到第三方内核源码上。ThreadX 暂缓，不拉取、不接入构建。
2. 提供 port 类型头。对象类型、栈类型、超时类型、`zepl_os_thread_id_t`（FreeRTOS 为 `TaskHandle_t`，RT-Thread 为 `rt_thread_t`）和存储大小宏放在该头。`ZEPL_OS_MSGQ_STORAGE_SIZE` 必须是整型常量表达式，只计算缓冲本身；RT-Thread 要把每条消息的 `struct rt_mq_message` 指针头和对齐填充算进去。先包含 `<errno.h>`，再为缺失的负 errno 提供 `#ifndef` 兜底。FreeRTOS 把队列与互斥返回值映射成这套负 errno，RT-Thread 把 `rt_err_t` 映射到同一套。五个 `deinit` 对全零控制块必须返回 0。ThreadX 暂缓；其单条消息上限 64 字节，超过该长度时不能直接用原生队列。
3. 实现上面 64 个内核函数。缺原生能力的放进 `src/osal/common/`，不在框架源码里补。FreeRTOS 需要公共实现兜底的是：带超时的 join、slab、初始化表、ISR 判定、bit 原子（`atomic.h` 只有字级比较并交换时用其循环实现）、延迟工作。`wait_data` 用 `xQueuePeek`，`purge` 用 `xQueueReset`。带 `_from_isr` 的函数在 port 内按 `zepl_os_is_in_isr()` 选择 `FromISR` 或 0 超时的普通 API。RT-Thread 需要兜底的是：带超时的 join、二值通知版 `wait_data`（无 peek）、初始化表（也可改用 `INIT_xxx_EXPORT`）。`deinit` 调对应 `rt_*_detach`。slab 用 `rt_mp`，原子用 `rtatomic.h`。Zephyr 保持 inline 直通，不走这套兜底。ThreadX 暂缓；它另外缺少 join、原子、ISR 判定和延迟工作。
4. 做优先级映射并核对内核配置。框架只写逻辑优先级，数值小者优先。RT-Thread 与 Zephyr 同向，FreeRTOS 由 port 取反。FreeRTOS 至少打开 `configSUPPORT_STATIC_ALLOCATION=1`、`configUSE_MUTEXES=1`、`configUSE_TIMERS=1`，并使 `configTIMER_TASK_PRIORITY` 高于业务线程。非零超时向上取整到至少 1 tick。临界区若使用只屏蔽部分中断的接口，已知差异表要写明实际屏蔽范围（R7）。RT-Thread 使用静态 `rt_*_init`、原生优先级继承互斥，以及可恢复的 `rt_hw_interrupt_disable`。定时器走硬 ISR 还是软定时器线程，由 `RT_USING_TIMER_SOFT` 决定。堆和栈大小走各内核自己的配置，不在框架里写死。ThreadX 暂缓；其互斥默认可递归，与 OSAL 不可重入互斥不一致。
5. 提供 port 的 Kconfig 片段，声明 `ZEPL_OS_HAS_*` 与 `ZEPL_OS_TIMER_RUNS_IN_ISR`。FreeRTOS 将该定时器宏置 0，因为回调在定时器守护任务，不是硬 ISR。RT-Thread 按 `RT_USING_TIMER_SOFT` 取值：软定时器为 0，默认时钟 ISR 为 1。`ZEPL_OS_HAS_DWORK` 只在 port 或 `src/osal/common/` 确实提供清单中 5 个延迟工作函数时为 1。FreeRTOS 没有原生延迟工作，未链入公共实现时必须为 0，此时 connectivity 模块不可选。ThreadX 暂缓，不添加它的 Kconfig 片段。
6. 提供初始化表与 `zepl_start()`。`ZEPL_INIT_DEFINE` 在非 Zephyr port 登记到按 `prio` 升序执行的表。FreeRTOS 没有链接段自动初始化，从表在内核启动钩子里调用，再进入应用线程。RT-Thread 可以复用同一张表，也可以改为 `INIT_xxx_EXPORT`，两种只能选一种，避免同一函数执行两次。`zepl_start()` 是框架启动入口。ThreadX 暂缓，它同样没有链接段自动初始化。
7. 接入配置生成。非 Zephyr 平台用 Kconfig 加 kconfiglib 生成 `zepl_autoconf.h`，框架继续使用现有 `CONFIG_*` 名字（D2）。FreeRTOS 另提供 `FreeRTOSConfig.h` 模板，其中的静态分配、互斥、定时器和 tick 与第 4 步一致，不另做一套默认值。RT-Thread 沿用自身 Kconfig，与 `conf/` 里已有片段对齐，不复制第二份默认值。ThreadX 的 `tx_user.h` 暂缓。
8. 提供日志钩子。`zepl_os_log_output()` 必须能在 ISR 里调用且不阻塞。宏和级别参数保持 §4.7 的形状。FreeRTOS 没有自带日志，钩子由 port 实现。RT-Thread 只有在所选 ulog 后端于 ISR 内不阻塞时才能桥接，否则 port 自己提供不阻塞的钩子。`sys_log` 仍是独立通道。ThreadX 暂缓。
9. 提供构建入口与工具链文件。每个 RTOS 一个 `ports/<rtos>/CMakeLists.txt`，引入内核、编译 Zeplod 库、链接测试或应用。Zephyr 的 west 路径保持不动。FreeRTOS 官方构建是 CMake，主机验证用 POSIX 与 MSVC-MinGW port。RT-Thread 官方构建是 SCons，可生成 CMake 工程，主机验证用 simulator、QEMU BSP 和 utest。ThreadX 虽有 CMake，本路线图不建立 `ports/threadx/`。
10. 先跑一致性测试，再跑框架测试套。FreeRTOS 在 S2 复用 `tests/osal/`，并补：join 后立即重建、挂起创建再命名再启动、`wait_data`、1 ms 睡眠、相对优先级顺序、定时器线程回调里调用 `_from_isr`、五类全零 `deinit` 幂等且 `deinit` 后可再用。这些用例对应 A2、A4、A5、A7、A8。`src/osal/common/` 的二值通知队列、公共 slab 和 join 包装只在 Zephyr 测试构建里作对照，不进产品构建。任一假设不成立就停手修订本文，不进入下一阶段。RT-Thread 在 S5a 跑同一套测试，并核对 `detach`、二值通知和消息头尺寸。ThreadX 没有测试任务。
11. 按需补板级服务，并写已知差异表。服务范围是 §4.11 的控制台、键值存储、看门狗、故障钩子和重启，到 S6 才按产品需要补齐。FreeRTOS 差异表至少包括：定时器守护任务上下文、临界区实际屏蔽深度、bit 原子的比较并交换循环，以及 S2 实测的额外 RAM（join 信号量与 `wait_data` 对象）。本文不估算该数值。RT-Thread 差异表至少包括：`rt_*_detach`、二值通知 `wait_data`、`rt_mq` 每消息头尺寸、硬/软定时器选择和 `RT_USING_TIMER_SOFT`。把 size 对比写进 `.github/workflows/ci.yml` 仍要另行核准（D8），本指南不修改 CI 文件。ThreadX 的差异只留在表 15，不排期。

## 7. 验收标准

**表 16　目标到验收的追溯**

| 目标 | 验收条件 | 判定方式 |
| --- | --- | --- |
| G1 | `python scripts/check_osal_boundary.py --goal` 退出码为 0 | 脚本输出 |
| G2 | CI（及本地矩阵）测试、sanitizer、twister、ARM 交叉构建全部通过。ARM 作业构建 nucleo_f767zi 默认应用后，用 `scripts/size_baseline.py` 取 `--size` 各项与原业务/框架目标文件函数数量（排除 `src/osal/` 新增跳板，或单列 1 个统一 `zepl_os_thread_trampoline`），与 S0 基线对比：各项变化不超过 0.5%，原目标文件函数数量不变。超出即判回归，定位原因并经 Owner 同意后才能进入下一波 | 构建与脚本退出码；基线文件 |
| G3 | S4（FreeRTOS）与 S5a（RT-Thread）完成后，`git diff --stat` 中 `src/core`、`src/data_bus`、`src/modules`、`src/services`、`src/app`、`include/zeplod` 相对 S3 结束点零改动；允许改动的只有各模块的 `CMakeLists.txt`、Kconfig 文件、`tests/CMakeLists.txt` 与 `tests/compat/` | diff 统计 |
| G4 | 一致性测试与框架测试套在 Zephyr、FreeRTOS 与 RT-Thread 上的结果 | 测试报告 |
| G5 | OSAL 接口清单与 §4.4 一致，无未使用的接口 | 评审清单 |

0.5% 是本稿给出的默认阈值，S0 记录基线后由 Owner 确认。函数数量取 ELF 中由 Zephyr SDK 的 `arm-zephyr-eabi-nm` 列出的函数符号数。修改 `.github/workflows/ci.yml` 增加 size 对比步骤属于 D8 的授权范围。

## 8. Owner 决策记录

以下决策按 Owner 指示及默认推荐口径落定，作为施工与独立复审依据。

**表 17　决策记录**

| 编号 | 决策项 | 落定方案 | 理由与约束 |
| --- | --- | --- | --- |
| D1 | 目标 RTOS 与顺序 | FreeRTOS（S2/S4）→ RT-Thread（S5a）；ThreadX 暂缓不排期 | 先用缺口最大的 FreeRTOS 验证抽象，再用 RT-Thread 复验 G3（无 peek 与 `detach` 语义）；ThreadX 按 Owner 明确要求暂缓 |
| D2 | 非 Zephyr 的配置入口 | Kconfig 加 kconfiglib | 复用现有 27 个配置片段与文档，避免两份默认值 |
| D3 | 公共头中立化口径 | 类型别名且 Zephyr ABI 不变 | 满足 G2；公共实现在 S2 FreeRTOS 与 Zephyr 对照测试中验证 |
| D8 | CI 变更 | 本地脚本立即实施；改 `.github/workflows/ci.yml` 需再核准 | `AGENTS.md` 规定未经明确授权不得改 CI 行为 |
| D12 | Zephyr 两种栈宏的处理 | 保留两套宏 | 统一会改变 `ipc_service_t` 在 Zephyr 上的布局，违背 G2 |
| D13 | 混合文件的处理 | 强制拆分为纯文件并按文件登记白名单 | 段级登记无法自动判定 |
| D14 | qemu_riscv32 门禁的级别 | 阶段节点级并在本地留证据 | 本地全矩阵在 S1 末与 S3 末各跑一次 |
| D4 | 测试迁移放在哪一波 | 放在 S3 的 2f 波 | 先在 ztest 上验证迁移后的测试等价 |
| D5 | `event_system_get_queue()` 的返回类型 | 改为 `zepl_os_msgq_t*` | Zephyr 上是别名，源码兼容 |
| D6 | 延迟工作的处理 | 可选能力加 Zephyr 直通 | 只有一个模块使用，公共实现随需求再补 |
| D7 | shell 的处理 | 白名单保留到 S6 | shell 不是内核依赖，抽象 7 个命令文件的收益低 |
| D9 | 非目标确认 | 不做 Linux/POSIX 原生 port | 延续 v2.0 |
| D10 | 命名确认 | `zepl_os_*`、`include/zeplod/zepl_os/`、`src/osal/` | 同左 |
| D11 | 冻结基线的保存位置 | 冻结后立即发布为受控 canonical 文档（OSAL-003） | 草稿目录被 Git 忽略，须入受控目录 |
| D15 | 6 个没有 Kconfig 定义的 CONFIG 宏 | 边界脚本豁免并登记为存量问题 | 补定义会改变配置行为，超出 N4 |
| D16 | G2 的 ARM 对比板 | `nucleo_f767zi` | `nucleo_f429zi` 默认应用链接失败，RAM 溢出 31892 字节（`kheap__system_heap` 0x10054，SRAM 区 0x30000）。Owner 改用 CI ARM 矩阵中已有的 `nucleo_f767zi`。该芯片 SRAM 合计 512 KB，其中 DTCM 128 KB，Zephyr 默认链接区 `sram0` 为 384 KB。不改应用默认配置，也不改 `.github/workflows/ci.yml` |

## 9. 评审记录

**表 18　前置评审轮次**

| 轮次 | 角色 | 结论 | 要点 |
| --- | --- | --- | --- |
| 第 0 轮 | 主控自查 | — | v3.0 |
| 第 1 轮 | 独立架构评审 | 不通过，阻塞冻结 | v3.0 有 Critical 2 项、Major 8 项。抽查 42 处代码锚点，41 处属实，1 处行号更正。主控逐条核实后修订为 v3.1 |
| 第 2 轮 | 独立架构评审，差异复审 | 不通过，阻塞冻结 | v3.1 关闭了第 1 轮的 2 项 Critical 与 6 项 Major；新增 4 项 Major，另有 2 处残留。主控逐条核实后修订为 v3.2，并自查出 1 处同类漏洞（测试里的 `<zephyr/ztest.h>`） |
| 第 3 轮 | 独立架构评审，差异复审 | 有条件通过 | 第 2 轮的 5 项 Major 与 2 处残留全部关闭。专项扫描新增 2 项 Major（`ota_module.c` 直接调用 MCUboot 而没有钩子；`zepl_test.h` 位置未定）与 7 项 Minor。前置评审到此达到 3 轮上限 |
| 条件项修订 | 主控 | 已修订为 v3.3/v3.4 | 2 项 Major 与 7 项 Minor 全部处理；补只读原型 script 并订正计数 |
| 外部评审 | 外部独立模型 | 不通过（3C / 5M / 2m） | 发现：C1 定时器回调/`_from_isr`/单核忙等/测试模拟 ISR 矛盾；C2 漏列 2 处 BSS 零初始化锁及持锁 `memset`/未 `detach` 破坏 FreeRTOS/RT-Thread 内核状态；C3 `wait_data` 计数信号量并发泄漏活锁与 RT-Thread `msgq` 消息头开销；M1 4 处签名不匹配；M2 `thread_self` 对外部线程语义缺失及漏列 `sys_watchdog.h` `k_tid_t`；M3 6 处规则漏检或源码细节；M4 非 Zephyr `errno` 兜底缺失；M5 范围需落定 FreeRTOS + RT-Thread、ThreadX 暂缓。m1/m2 为配置细节与日志计数修正 |
| v3.5 整改 | 主控 | 已修订为 v3.5 | 全部 3C + 5M + 2m 已逐条落入设计稿与原型脚本，提交独立架构复审 |
| 独立复审 | 独立架构评审 | 不通过（3C / 3M / 3m） | 发现：C-1 `event_timer.c:457` 漏改及单核纯 `yield` 对低优先级 Timer Daemon 饥饿（含 `event_queue.c:97`）；C-2 `test_data_bus.c`/`test_event_priority.c` 模拟 ISR 测试走 `data_bus_publish`/`event_queue_enqueue` 缺具体方案；C-3 漏列 7+ 处模块/服务重复 `init`/`memset`、缺 `zepl_os_thread_deinit()`、`sys_log`/`sys_wdt`/`sys_mem` 探测锁并发漏洞；M-1 表 5–10 实为 63 个函数误计 64；M-2 `sys_timer.c:132,774`、`event_queue_enqueue_isr` 导出与 `storage_size` 衔接；M-3 `test_event_priority.c:643` 回调调 `k_timer_start` 与 `thread_get_id` 未创建边界；m-1/m-2/m-3 为文档残留、`errno.h` 包含顺序与 `__alignof__`/`WDT_OPT_NONE` 细节 |
| v3.6 整改 | 主控 | 已整改 | 全部 3C + 3M + 3m 已逐条闭环（含补入 `zepl_os_thread_deinit()` 后表 5–10 精确合计 64 个函数） |
| 独立差异复审 | 独立架构评审 | 有条件通过 → 条件已解除（冻结） | 确认 3C/3M/3m 全部闭环、9 类原型计数完全吻合；提出 2 项极窄解除条件（`sys_memory.c` 保持连续锁布局以维护 `lock_order` 同层地址单调性、明确全部 5 类 `deinit` 对全零对象幂等）。主控已按条件修订定稿并自核确认，标为**已冻结基准 v3.6** |

本表的轮次编号与 §5 的风险编号 R1 到 R16 无关。

## 10. 相对 v2.0 的变化

- 基于当前代码重新取证。v2.0 写于多数重构之前，其引用的文件拆分状态与现状不符。
- 耦合面从「内核原语」扩展为内核、配置、日志、原子、初始化、测试、构建七类，并给出量化基线。
- 明确 Zephyr port 的形态是类型别名加 inline 直通。
- 新增五条可移植性硬规则。
- 新增 `k_poll` 的替身接口、延迟工作可选能力、配置层、测试层、构建层。
- RTOS 从 3 个扩到 6 个，给出能力对照与移植工作清单。
- 删除与本设计无关的 MCU AI 与板级抽象 API 章节。
- 第 1 轮评审后的调整：第二个 RTOS 的 OSAL 薄片前移为 S2；新增前置假设 A7、A8；`wait_data` 改为只等待不消费；白名单改为文件级并拆分混合文件；保留两套栈宏；日志宏保留级别参数；补齐工具宏的量化；补全 G2 阈值与 G3 的允许改动范围；超时取整规则写入契约。
- 第 2 轮评审后的调整：中立集排除 Zephyr port 目录；边界规则改为覆盖全部 `k_` 前缀，并补齐时间、字节序函数与 `MIN`、`MAX`、`BIT`；`--goal` 模式忽略注释并引入 CONFIG 豁免清单；`purge` 契约补「通知对象与队列保持一致」；S2 增加 `src/osal/common/` 的对照测试；G2 的采集脚本与执行位置落定在 CI 的 ARM 作业；测试源码改用 `zepl_test.h`；接口清单补齐配置、日志与工具宏。
- 第 3 轮评审后的调整：补 MCUboot 的两个钩子与 `recovery_policy.c` 的重启钩子；`zepl_test.h` 定在 `tests/compat/` 并在 S1 引入；边界脚本增加映射审计模式，映射表由主控的只读原型结果初始化；中立集引用的 Zephyr 自带 `CONFIG_*` 按原型结果订正为 9 个；伪 CONFIG 宏订正为 6 个。
- 为外部评审做的调整：新增 §12 评审须知；保留只读原型脚本，并按它的输出订正 3 处计数；澄清 `CONFIG_WATCHDOG` 已由根 `Kconfig:685` 声明；登记许可证标注不一致的顺带发现。

- 外部评审与独立复审后 v3.5/v3.6 的调整：
  - 路线图落定：FreeRTOS（S2+S4）→ RT-Thread（S5a）纳入本次必做，ThreadX（及 RTX5/NuttX）归入 S5b 暂缓；
  - 定时器与 ISR 契约闭环：`_from_isr` 明确为 T/I 安全、`event_queue.h` 导出 `event_queue_enqueue_isr` 供 `event_publish_common(..., from_isr=true)` 直调、`event_timer.c:457-460,657-660` 与 `event_queue.c:97-99` 在 `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` 下改短睡眠退避、4 处模拟 ISR 测试闭环；
  - 对象生命周期闭环：补 `zepl_os_{thread,mutex,sem,msgq,timer}_deinit()`（全部支持全零未初始化控制块幂等安全返回）并禁止持锁/未 `deinit` 下 `memset` 或二次 `init`，S3 2b/2d 将单锁 `sys_log`/`sys_wdt` 移出结构体改为静态 `DEFINE`，`sys_memory.c` 保持 `pools[]`/`tracker` 连续锁布局并用 `g_sys_mem_init_lock` + 规范 `unlock`/`deinit` 维护同层锁序单调性，同时覆盖全仓 7+ 处模块/服务；
  - 无 peek 队列闭环：`wait_data` 改为二值通知信号量（max=1）+ 非空复核，消除计数泄漏活锁；明确 `ZEPL_OS_MSGQ_STORAGE_SIZE`（编译期整型常量，计入 RT-Thread 每消息头开销）覆盖 `sys_timer.c:132`、`event_system.c:33`、`ipc_service.h:202-206` 与 `event_queue_init`；
  - 接口与类型订正：`zepl_os_thread_id_t` 与 `zepl_os_thread_get_id`（含未创建/已销毁返回契约与 6 处公共头锚点）、单参线程入口加跳板、`zepl_os_atomic_cas` 按值传旧值、`zepl_os_slab_free` 去多余取址、补 `zepl_os_dwork_fn_t`、`zepl_platform_reboot(type)`、先 `#include <errno.h>` 再 `#ifndef` 兜底、表 5–10 精确核对为 64 个函数；
  - 边界规则与原型补齐 `__ASSERT_NO_MSG`、`SYS_REBOOT_*`、`BOOT_UPGRADE_*`、`WDT_FLAG_RESET_SOC`、`WDT_OPT_NONE`、`device_is_ready` 并重测计数。

## 11. 变更记录

**表 19　变更记录**

| 版本 | 日期 | 摘要 |
| --- | --- | --- |
| v3.6 施工修订 | 2026-12-06 | Owner 将 G2 对比板改为 `nucleo_f767zi`（D16），并补 OSAL-013 的 64+5 接口清单与 11 步移植指南初稿。冻结评审史不改写 |
| v3.6 | 2026-12-06 | 闭环独立复审 3C/3M/3m 及差异复审 2 项解除条件（`sys_memory.c` 连续锁序与全零 `deinit` 幂等），确认通过并冻结 |
| v3.5 | 2026-12-06 | 闭环外部评审 3C/5M/2m，落定 FreeRTOS + RT-Thread 路线图、ThreadX 暂缓 |
| v3.4 | 2026-12-06 | 为外部评审补充评审须知，保留原型脚本并订正计数；待外部评审与冻结 |
| v3.3 | 2026-12-06 | 处理第 3 轮的条件项与 Minor，并用只读原型补齐映射表；待 Owner 定点核对与冻结 |
| v3.2 | 2026-12-06 | 按第 2 轮评审意见修订；第 3 轮评审有条件通过 |
| v3.1 | 2026-12-06 | 按第 1 轮评审意见修订；第 2 轮评审不通过 |
| v3.0 | 2026-12-06 | 基于当前代码重新论证；第 1 轮评审不通过 |
| v2.0 | 2026-05-22 | 收窄为仅 RTOS；未实施 |

## 12. 给外部评审者的说明

本节保留作为历史外部评审基线说明（原面向 v3.4 起草；当前最新已修订至 v3.6）。评审对象路径 `docs/superpowers/specs/2026-12-06-OSAL-cross-platform-design.md`；代码基线是分支 `feature/osal` 上的 main@c033b72，本稿没有改动任何 C/H、构建或测试文件。设计草稿所在目录 `docs/superpowers/` 被 Git 忽略；本文件最初是该冻结稿（sha256 前 12 位 `42976a6dad7d`）的受控发布副本。2026-12-06 的施工修订只改 G2 板型并补移植指南初稿，不改写本节的评审史。

### 12.1 证据的可信度分级

稿内事实的验证程度分三等，评审时请区别对待，见表 20。

**表 20　证据分级**

| 等级 | 含义 | 稿内位置 |
| --- | --- | --- |
| 主控实测 | 主控在本机运行命令得到，命令与退出码可复现 | 表 1 的计数、§6 S0 的原型结果、文档门禁 |
| 代理核实 | 只读代理依据源码盘点、资料代理依据官方仓库核实；主控抽查了其中一部分 | 表 2、§2.2 的代码锚点（第 1 轮评审抽查 42 处，41 处属实）、表 4 的 RTOS 事实 |
| 推断或未实测 | 尚无实测支撑，靠后续阶段验证 | 表 3 的 A1 到 A8 |

### 12.2 未经独立复核的改动

内部独立评审共 3 轮，已到规则上限。第 3 轮之后由主控自行修订、没有经过独立复核的改动如下，请重点核对。

1. §4.4 的类型一览，以及新增的 `ZEPL_OS_STACK_ARRAY_DEFINE`、`ZEPL_OS_SEM_DEFINE`、`ZEPL_LOG_LEVEL_*` 与 4 个字节序函数。
2. §4.6 第 3 条：中立集引用的 9 个 Zephyr 自带 `CONFIG_*` 的处理方式，以及 `CONFIG_WATCHDOG` 不另设能力宏的理由。
3. §4.9：`zepl_test.h` 定在 `tests/compat/`，并在 S1 引入。
4. §4.11 的表 12：新增 MCUboot 的两个钩子。
5. §6 S0：九类规则、`--audit` 模式、6 个伪 CONFIG 宏的豁免清单，以及引用原型输出的那组计数。
6. v3.4 的订正：伪 CONFIG 宏由 5 个改为 6 个，补上 `CONFIG_SYS_MEMORY_DEBUG`；重启调用由 3 处改为 4 处。

### 12.3 建议的重点

- G1 与 G2 的验收是否按字面可达：中立集、白名单与九类规则之间有没有互相矛盾、或会让目标不可达的定义。这是内部评审三轮反复出现的问题类型。
- 表 3 的 A1 到 A8 是否覆盖了真正的风险，验证方式是否可执行。
- §4.4 的接口契约逐条对照 §2.2 的十条语义，找遗漏、二义或自相矛盾。
- 有没有应剔除的过度设计，或被遗漏的必做项。
- §8 各项的推荐是否成立。

### 12.4 复现

- 文档门禁：`AGENTS.md` 第 4 节列出的文档检查命令，v3.4/v3.5/v3.6 仅修改草稿与原型时保持通过。
- 边界规则原型：在仓库根执行 `python docs/superpowers/specs/2026-12-06-osal-boundary-prototype.py`。脚本只读，输出去掉注释与字符串后中立集内按九类规则命中的不同符号，以及每个 Zephyr 自带配置符号和非内核 Zephyr 头所在的文件。
- 构建与测试未运行，因为没有代码改动。

### 12.5 输出格式

请给出结论（通过、有条件通过、不通过）与一句话理由；发现按 Critical、Major、Minor 分级，每条写位置（章节或文件:行号）、证据、影响与建议；另列抽查过的锚点清单。

