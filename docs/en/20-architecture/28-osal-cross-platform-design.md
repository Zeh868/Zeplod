> Language: **English** | [中文](../../zh-CN/20-架构设计/28-OSAL跨平台适配设计.md)

> Controlled publication of frozen baseline v3.6. Source sha256 prefix `42976a6dad7d`. That hash names the draft at freeze time. The 2026-12-06 Owner amendment in this controlled copy changes the G2 ARM board to `nucleo_f767zi` and adds the 64-plus-5 interface list plus the 11-step porting-guide draft (OSAL-013). Application defaults and CI are unchanged.

# OSAL cross-RTOS adaptation design (v3.6)

> Status: **frozen baseline v3.6** (independent architecture re-review and release conditions closed; scope is FreeRTOS plus RT-Thread; ThreadX is deferred). Three internal pre-reviews; round 3 was conditional pass. External review found 3C/5M/2m and produced v3.5. Independent re-review found 3C/3M/3m and produced v3.6. A difference re-review was conditional pass; both release conditions were filled and the baseline was frozen for implementation.
> Replaces `2026-05-22-OSAL-cross-platform-design.md` (v2.0, not implemented). Differences are in section 10.
> Evidence baseline: branch `feature/osal`, based on main@c033b72. Line numbers refer to that tree as read on 2026-12-06.
> How RTOS facts were checked is in section 3.3. Entries marked unverified are not design evidence.

## 0. Summary

This design removes Zephyr from the framework source so more than one RTOS can sit behind a stable seam. The Owner roadmap implements **FreeRTOS** and **RT-Thread** in this effort. **ThreadX, CMSIS-RTX5, and NuttX are deferred and not scheduled.** Four conclusions follow.

1. The kernel coupling surface is narrow. `src/` and `include/` are 136 C/H files and about 39 thousand lines. About 47 `k_*` functions and 9 kernel object kinds are used. The bulk is elsewhere: configuration (`CONFIG_*` 1112 sites, `IS_ENABLED` 229), logging (`LOG_*` 698), atomics (about 480), and the test framework (all 41 test files depend on ztest).
2. The existing portability base is better than expected. Thread lifetime is already bounded join, no abort on failure, and cooperative exit. Timer expiry callbacks are already non-blocking. Three business backend interfaces are already RTOS-neutral. Three sites lock a mutex and then `memset` it, `sys_timer` inits again, and timer callback context differs across kernels. Those close in the OSAL contract and in S3.
3. The recommended shape is one `zepl_os_*` API and one port per RTOS. The Zephyr port is type aliases plus inline passthrough. It adds no call overhead. Public headers keep their Zephyr ABI and source compatibility.
4. Stages are S0 guardrails and baseline, S1 OSAL and the Zephyr port, S2 a FreeRTOS OSAL slice, S3 framework migration, S4 the framework on FreeRTOS, and S5a the full framework on RT-Thread with a G3 re-check. S5b (CMSIS-RTX5, NuttX, ThreadX) and S6 (platform services) are on demand. S0 through S4 and S5a are in this roadmap. The abstraction is measured on FreeRTOS in S2 before the large migration in S3.

Owner decisions are in section 8. The roadmap (FreeRTOS in S2/S4, RT-Thread in S5a, ThreadX deferred) and D2 through D16 are settled. A real edit of `.github/workflows/ci.yml` under D8 still needs a separate approval before CI is changed.

## 1. Goals, non-goals, and constraints

### 1.1 Goals

Each goal traces to the acceptance rules in section 7.

- G1 RTOS-neutral: the neutral set in section 4.1 has no `#include <zephyr/...>` and does not call kernel or subsystem APIs. A script enforces this.
- G2 Zephyr zero regression: default app and test behavior stay the same. Public headers keep Zephyr ABI and source compatibility. The Zephyr path adds no call overhead.
- G3 Incremental porting: a new RTOS needs a port directory, a build and config entry, startup glue, and optional board services. It does not change framework code.
- G4 Verifiable: every port runs the same OSAL conformance tests and the same framework tests.
- G5 No extra surface: OSAL covers only primitives the framework uses, as listed in section 2.2.

### 1.2 Explicit non-goals

**Table 0. Non-goals**

| ID | Non-goal | Note |
| --- | --- | --- |
| N1 | Native Linux/POSIX port | Same as v2.0. Linux stays with Lixlod. PC debug keeps using `native_sim`. Confirmed in D9 |
| N2 | A unified peripheral, driver, or devicetree abstraction | GPIO, UART, flash, and the watchdog stay in platform glue, not in OSAL |
| N3 | Cross-RTOS equivalents of Zephyr-only subsystems | settings/NVS, mcumgr, net_mgmt, and the Zephyr shell get a backend seam only. Implementations are on demand |
| N4 | Changing the meaning or behavior of public APIs | Includes thread lifetime and the event-system contract |
| N5 | Upgrading Zephyr, changing the west/Kconfig main flow, or changing current CI boards | A new CI job needs a separate approval. See D8 |
| N6 | Refactoring framework internals during S1 through S4 | Mechanical replacement first. No drive-by cleanup |
| N7 | Vendoring RTOS kernel sources into this repository | Each port includes kernel headers from an external path |

### 1.3 Constraints

- C1 Follow `AGENTS.md` sections 4 through 8: C11 and naming, Chinese Doxygen, include order, lock rank, event-system rules, and the single source of `APP_INIT_PRIO_*` and `APP_VERSION`.
- C2 Published contract: `APP_VERSION` is 1.0.0. Type changes in public headers must stay source-compatible on Zephyr.
- C3 The CI main path stays Zephyr 4.3.0 plus `native_sim`. `qemu_riscv32` is for local Windows only and is not in CI (D14).
- C4 Coverage gates are by path (`src/core` at least 80 percent, and so on). S1 through S4 do not move existing files. Splits only add files.
- C5 Each RTOS kernel license is permissive (table 4). Port code only includes kernel headers and takes on no extra license duty.
- C6 `docs/superpowers/` is ignored by `.gitignore` line 61. The design draft is a local file and is not versioned. The frozen baseline must be published as this controlled canonical document (OSAL-003).

### 1.4 Lane

This design is a new module, a cross-module refactor, and an architecture change. The standard lane applies: five-part argument, independent pre-review, Owner freeze, PANEL, a clean implementation session, wave review, and close-out. The design session stopped at independent pre-review and did not change any C/H file.

## 2. Evidence from the current tree

### 2.1 Coupling counts

Table 1 counts `src/` and `include/`. Counts are identifier occurrences and include declarations and comments.

**Table 1. Zephyr dependency baseline (`src` + `include`, 136 C/H files, about 38.9 thousand lines)**

| Class | Metric | Count |
| --- | --- | --- |
| Headers | Files with `#include <zephyr/...>` | 90 / 136 |
| | `logging/log.h`, `kernel.h`, `init.h`, `sys/util.h`, `sys/atomic.h` | 67, 50, 24, 21, 15 files |
| Kernel calls | Kinds of `k_*` function | about 47 |
| | Six most common | `k_mutex_unlock` 177, `k_mutex_lock` 103, `k_spin_unlock` 71, `k_spin_lock` 47, `k_uptime_get_32` 44, `k_malloc` 38 |
| | Macros | `K_FOREVER` 122, `K_NO_WAIT` 50, `K_MSEC` 40, `K_MEM_SLAB_DEFINE` 15, `K_KERNEL_STACK_MEMBER` 9, `K_THREAD_STACK_SIZEOF` 10, `K_MUTEX_DEFINE` 7 |
| Utility macros | `ARG_UNUSED` | 229 sites, 44 files (40 in public headers) |
| | `ARRAY_SIZE`, `CONTAINER_OF`, `MIN`, `MAX`, `BIT`, `__aligned`, `__noinit`, `ATOMIC_INIT` | 10, 2, 11, 2, 2, 5, 1, 10 |
| | `sys_get_le16` and related byte-order functions, `printk` | 7 sites; 19 sites in 3 files |
| shell | `shell_print`, `shell_error`, `SHELL_CMD`, `SHELL_STATIC*`, `SHELL_SUBCMD*` | 110, 18, 31, 9, 9, all inside 7 files |
| Atomics | `atomic_*` calls | about 480 (`atomic_get` 214, `atomic_set` 166, `atomic_inc` 49, `atomic_dec` 22, `atomic_cas` 15, and others) |
| Config | `CONFIG_*` | 1112 sites, 206 symbols |
| | `IS_ENABLED(` | 229 |
| Logging | `LOG_INF`, `LOG_WRN`, `LOG_ERR`, `LOG_DBG` | 620 sites in the neutral set with comments removed, 698 including `LOG_MODULE_*` and `LOG_LEVEL_WRN`. `SYS_LOG_HEXDUMP_*` at `include/zeplod/sys_log.h:183,185` is a Zeplod macro |
| | `LOG_MODULE_REGISTER`, `LOG_MODULE_DECLARE` | 59 and 18 with comments removed (47 and 18 in raw text) |
| Init | `SYS_INIT(` | 29 with comments removed |
| Assert | `BUILD_ASSERT`, `__ASSERT`, `__ASSERT_NO_MSG` | 24, 4, 3 with comments removed |
| Public headers | `#include <zephyr/...>` under `include/zeplod/` | 14 headers, 19 sites |
| | Zephyr types embedded by value | `struct k_mutex` 6, `struct k_thread` 5, `struct k_msgq` 3, `struct k_sem` 2, `atomic_t` 9, plus 3 `struct k_thread*` pointer members |
| | Zephyr types in public signatures | `k_timeout_t` 4; one return `struct k_msgq*`; `k_tid_t` parameters at `sys_watchdog.h:154,161,168` |

`tests/` is the other heavy surface: 41 sources, about 15.7 thousand lines, every file includes `<zephyr/...>`. `ZTEST` 502, `ZTEST_SUITE` 42, `zassert_*` about 2970. Direct kernel API and timeout macros about 440 (`k_*` calls 228). `atomic_*` about 340.

### 2.2 Kernel semantics the OSAL must carry

These ten items are the semantics OSAL must preserve. Each one has a code anchor.

1. **Threads.** Twelve `k_thread_create` calls, all with options 0. Stacks are caller-provided. Both Zephyr stack kinds exist: `K_KERNEL_STACK_MEMBER` 9 times (including the two stacks in `ipc_service_t` at `include/zeplod/ipc_service.h:209,211`), `K_THREAD_STACK_DEFINE` 4, `K_THREAD_STACK_SIZEOF` 10. `src/services/sys_watchdog.c:112,309` mixes `K_KERNEL_STACK_MEMBER` with `K_THREAD_STACK_SIZEOF`. S3 wave 2d must switch that to `ZEPL_OS_KSTACK_SIZEOF`. Seven creates are suspended (`K_FOREVER`, four of them in examples) and later `k_thread_start` (for example `src/core/event_dispatcher.c:493-511`). Five run immediately (`src/data_bus/data_bus.c:172-174`, `src/modules/ipc_service/ipc_service_lifecycle.c:168-185`, and others). Join takes a timeout, default 500 ms (`include/zeplod/zepl_thread_service.h:20`). On timeout the thread stays started so join can be retried. There is no abort (`event_dispatcher.c:522-536`, `ipc_service_lifecycle.c:280-293`). Stop called from the service thread compares `k_current_get()` and returns `-EDEADLK` (`ipc_service_lifecycle.c:250-253`). `lock_order`, `event_sticky`, `ipc_service`, and `sys_watchdog` also use `k_current_get()` as the id of `main` or of a thread created outside Zeplod. `k_thread_abort` has zero calls in `src/`. Four hits are comments saying a timed-out join must not abort because the thread often holds locks (`src/services/sys_watchdog.c:350`).
2. **Mutexes.** Priority inheritance and timed lock are required. No recursive lock dependency was found. Three sites assume a BSS-zeroed `k_mutex` can be locked, which is Zephyr-specific: `src/services/sys_memory.c:653-654`, `src/services/sys_watchdog.c:216`, and `src/services/sys_log.c:322`. Those re-init paths `memset` the object while the lock is still held, then call `k_mutex_init` again. At least seven more module or service sites `memset` or `init` an already initialized kernel object on repeat init, destroy, or slot reuse without `deinit`: `ipc_service_lifecycle.c:93-125`, `ipc_pending_table.c:57`, `event_dispatcher.c:359,421,609-641`, `event_system_lifecycle.c:166,174,426-494`, `event_queue.c:540,1061-1105`, `data_bus.c:158,162,190-280`, `module_manager_lifecycle.c:31-32,223-293`, `sys_timer.c:204-205,227,254,346-347`, `sys_watchdog.c:111,233,253`. On FreeRTOS, unlocking is required or the task TCB `uxMutexesHeld` and priority inheritance break. On RT-Thread, `memset` or a second `init` without `detach` corrupts the global `rt_object_container` list. `K_MUTEX_DEFINE` appears 7 times.
3. **Spinlocks and interrupt lock.** The three `k_spinlock` objects in `src/core` are not shared with ISRs. ISR calls are rejected (`src/core/event_memory.c:475`, `event_sticky.c:250`, `lock_order.c:186`). The data-bus `g_ready.lock` and channel locks are shared by the ISR publish path and threads (`src/data_bus/data_bus_ready.c:98-106` `data_bus_ready_signal`, `data_bus_channel.c:464`). `irq_lock` appears once (`event_memory.c:94`). `zepl_lock_enter` and `zepl_lock_exit` use `k_spinlock` and `k_is_in_isr` (`src/core/lock_order.c:165-330`).
4. **Semaphores.** Counting and binary semaphores, `K_SEM_MAX_LIMIT`, and `k_sem_reset`. IPC gives are all in thread context (`src/modules/ipc_service/ipc_service_call.c:110,444-450`, `ipc_service_dispatcher.c:119`). The data-bus ISR publish path goes through `data_bus_ready_signal` (`src/data_bus/data_bus_ready.c:129`), takes the spinlock, and calls `k_sem_give(&g_dispatcher_sem)`. That function is used from both threads and ISRs. The same path logs (`data_bus_channel.c:649`).
5. **Message queues.** Static buffers (`include/zeplod/ipc_service.h:198-206`). Thread-side put uses a timeout and retries in slices after `-EAGAIN` (`src/core/event_queue.c:167-186`, `ipc_service_lifecycle.c:33-47`). ISR put is always `K_NO_WAIT` and drops when full (`event_queue.c:569-576`). `k_msgq_purge` appears 3 times (`ipc_service_lifecycle.c:338-339`, `src/services/sys_timer.c:252`). `k_msgq_get_attrs` is the consistent snapshot of full and capacity (`event_queue.c:367`). `k_msgq_num_used_get` is used on the ISR-safe enqueue record path (`event_queue.c:217-219`). `k_poll` waits until the queue is non-empty without taking a message, so the wait sits outside the reorder lock (`event_queue.c:718-748`).
6. **Memory.** `K_MEM_SLAB_DEFINE` 15 times, covering event shells, event data, debug tracks, bus channels, and bus blocks (`src/core/event_memory.c:36-61,440`, `src/data_bus/data_bus_channel.c:39`, `data_bus_memory.c:31-55`). ISR slab alloc is always `K_NO_WAIT`. `k_malloc` and `k_free` are the thread-path fallback (`event_queue.c:125`, `data_bus_channel.c:90-91`). `sys_memory` is a private first-fit allocator and does not use the kernel heap (`src/services/sys_memory.c:132-138`). `ipc_shared_mem` is a private fixed-block pool and does not use `k_mem_slab`.
7. **Timers.** `event_timer` uses a static `k_timer` slot pool (`src/core/event_timer.c:55,636`). `sys_timer` uses one `k_timer` per timer. `k_timer_init` appears 3 times, all with three arguments and `stop_fn` NULL (`event_timer.c:636`, `src/services/sys_timer.c:205,346`). Expiry callbacks only allocate from a slab, call `event_publish_from_isr` or post a queue item (`sys_timer.c:774`), and update atomics (`event_timer.c:205-219`, `sys_timer.c:763-777`). Work that needs a thread is done by the service thread (`sys_timer.c:861-899`). After `k_timer_stop`, `timer_cancel_common` (`event_timer.c:457-460`) and `event_timer_pool_cancel_all` (`event_timer.c:652-660`) `k_busy_wait(50)` until `EVENT_TIMER_SLOT_FIRING` clears. `event_queue_reorder_begin` (`event_queue.c:97-99`) `k_yield()` until `isr_ops_in_flight` is zero. On a single core, if the timer runs on a daemon thread (FreeRTOS) and the caller priority is not below that thread, busy-wait or a pure yield starves the callback thread. S3 wave 2d must sleep briefly with `zepl_os_thread_sleep(ZEPL_OS_MS(1))` when `ZEPL_OS_TIMER_RUNS_IN_ISR == 0`. Tests simulate an ISR with `k_timer` at `test_data_bus.c:189-194,992`, `test_event_priority.c:82-93,588,643,702`, and `test_event_sticky.c:446`. `test_data_bus.c:193` calls `data_bus_publish`, `test_event_priority.c:87` calls `event_queue_enqueue`, and `:643` calls `k_timer_start` from the callback.
8. **Time.** `k_uptime_get` and `k_uptime_get_32`, `k_msleep` and `k_sleep`, time-point conversion (`sys_timepoint_calc`, `sys_timepoint_timeout`, `sys_timepoint_expired`), `k_cycle_get_64` plus `sys_clock_hw_cycles_per_sec` for latency stats (`src/core/event_dispatcher.c:1236-1248`), and `k_busy_wait` 3 times. Seven 1 ms sleeps (`src/core/event_system_lifecycle.c:31,85`, `src/data_bus/data_bus.c:249`, `data_bus_consumer.c:253`, `src/modules/module_manager.c:74`, `module_manager_lifecycle.c:142,200`) depend on a non-zero timeout waiting at least one tick.
9. **Atomics.** Public fields include `registered`, `in_flight`, `draining`, `shutdown`, `stop_in_progress`, `ref_count`, and `completed` (`include/zeplod/event_system.h:281`, `module_base.h:177-178`, `ipc_service.h:119,228-229`, `ipc_shared_mem.h:127,144`). Operations used are get, set, inc, dec, add, cas, clear, and the bit operations `atomic_test_and_set_bit` and `atomic_clear_bit` (`src/core/event_system_lifecycle.c:30-40`). All 19 `atomic_cas` call sites pass the old value by value, usually the literals `0` or `1`.
10. **ISR check and delayable work.** `k_is_in_isr` appears 32 times for publish dispatch, lifetime rejection, and timer submit gating. `event_publish_from_isr` (`src/core/event_system_publish.c:196,222`) still goes through `event_queue_enqueue`, which calls `k_is_in_isr()` again. When a timer callback runs in thread context (the FreeRTOS timer daemon), `k_is_in_isr()` is false and the path wrongly takes the locking `event_queue_enqueue_thread()`. S3 wave 2d must make `event_publish_common(..., from_isr=true)` call `event_queue_enqueue_isr()` directly. Delayable work exists only in `src/modules/connectivity/connectivity_module.c`: a private work queue plus `k_work_delayable` (`:101-102,215-217,794-796,876-882`).

Thread priority uses Zephyr's numeric direction. The dispatcher thread defaults to 5, range 1 through 15. The Kconfig comment says lower means higher (`Kconfig:64-69`).

### 2.3 Non-kernel coupling

Table 2 lists Zephyr dependencies outside the kernel.

**Table 2. Subsystem dependencies and existing seams**

| Subsystem | Use | Judgment |
| --- | --- | --- |
| Logging | 67 files call `LOG_*` directly | Hard coupling. Levels are not uniform: `CONFIG_SYS_LOG_LEVEL` 37, `CONFIG_DATA_BUS_LOG_LEVEL` 5, `CONFIG_THREAD_IPC_SERVICE_LOG_LEVEL` 2, and one each of `CONFIG_THREAD_IPC_SERVICE_SHARED_MEM_LOG_LEVEL`, `LOG_LEVEL_WRN`, and a register with no level. `LOG_MODULE_DECLARE` 18. `src/services/sys_log.c:19` includes unused `<zephyr/logging/log_ctrl.h>` (remove in S3 2e). `sys_log` is its own channel (printk, a static ring, optional RTT), not a wrapper of Zephyr logging (`src/services/sys_log.c:228-284`) |
| Console | `printk` 19 | `src/services/sys_memory.c` 10 (memory dump), `sys_log.c` 6, `src/app/app_main.c` 3 (banner) |
| shell | 7 files register 8 top-level commands and about 32 subcommands | Hard coupling. Handler signature `int (*)(const struct shell *, size_t, char **)`, gated by `CONFIG_SHELL` and each `*_SHELL` |
| Key-value store | Only the 4 settings calls in `src/app/app_kv.c:557-579` | Clear seam. Minimum interface is init, save, and load |
| OTA | `src/modules/ota/ota_transport_mcuboot.c:69-164`, `ota_transport_mcumgr_smp.c:57-199`, `src/modules/ota/ota_module.c:672,678,821` | Transport backends are RTOS-neutral. The two implementations depend on MCUboot and mcumgr. `ota_module.c` itself calls `boot_write_img_confirmed`, `boot_request_upgrade`, and `sys_reboot`, so it needs platform hooks (section 4.11) |
| Network | wifi, ethernet, and cellular backends | The backend interface is RTOS-neutral (`include/zeplod/connectivity_backend.h:44-77`). Implementations depend on the Zephyr network stack |
| Watchdog | `src/services/sys_watchdog.c:161-207,713-726` | The hardware path is inside `#ifdef CONFIG_WATCHDOG`. Thread identity is a `k_tid_t` plus a caller-supplied name |
| Fault dump | `src/services/sys_fault_dump.c:19,55,59` | Uses `__noinit` retained RAM and a spinlock. `k_sys_fatal_error_handler` is not implemented. The fault hook itself is missing |
| Reboot | `src/modules/ota/ota_module.c`, `src/modules/recovery/recovery_policy.c`, `src/services/sys_watchdog.c` | Three neutral-set files include `<zephyr/sys/reboot.h>` and call `sys_reboot` four times. All of them move to the reboot hook |
| Devicetree and drivers | `sys_watchdog.c:173-181`, `src/modules_examples/example_module_gpio.c:34-40`, `example_module_uart.c:147-180` | Only watchdog probe and two example modules |
| Config entry | `include/zeplod/app_config.h:22` | The only framework header that includes `<zephyr/autoconf.h>` |

The three business backend interfaces (connectivity, ota_transport, remote_ops_backend) use only `void*` and `stdint`. A null backend does not depend on Zephyr APIs. That seam already exists.

### 2.4 Build, tests, CI, and document governance

Build facts set the size of S4.

- Root `CMakeLists.txt:124` calls `find_package(Zephyr)`. Module `CMakeLists` files use `target_sources(app PRIVATE ...)`. The tree has no `zephyr_library_*` and no `zephyr_linker_sources`.
- Root `Kconfig:6` has `rsource "Kconfig.zephyr"`. Seven Kconfig files reference 21 Zephyr symbols through `select` or `depends on`, such as `select POLL` at `Kconfig:13` and `select REBOOT` at `Kconfig:666`.
- `tests/CMakeLists.txt` selects sources by `CONFIG_*` (`:64-255`) and hard-codes include paths (`:260-273`).
- CI tracks Zephyr 4.3.0: `native_sim` runs about 17 `CONF_FILE` groups, with gcovr coverage gates, asan/ubsan, and twister, plus three ARM board cross-builds. CI does not run `qemu_riscv32`. That board is only the Windows default of `scripts/run_tests.ps1`.
- A new canonical document must exist in Chinese and English and be registered in `BILINGUAL_MAPPING` in `scripts/lint_docs.py:27-71`, the document index, and the code-to-doc map.

One finding is out of scope and is recorded, not fixed: root `CMakeLists.txt:3` says `SPDX-License-Identifier: GPL-3.0`, root `Kconfig:2` says `Apache-2.0`, and the repository also has `LICENSE_COMMERCIAL.md`. The Owner confirms the license statement. C5 talks only about RTOS kernel licenses.

### 2.5 Assumptions and how they are checked

Table 3 lists assumptions that were not yet measured. S2 must check A2, A4, A5, A7, and A8 before S3 starts. A3 is checked in the first S4 package. If any assumption fails, stop and revise this design. Do not enter the next stage with a known break.

**Table 3. Assumptions**

| ID | Assumption | State | Check |
| --- | --- | --- | --- |
| A1 | Type aliases plus inline passthrough keep public-header ABI and runtime behavior on Zephyr | Inferred from source, not measured | Full test matrix in S1 and on every S3 wave. Each wave's CI ARM job compares `--size` and function counts with the S0 baseline |
| A2 | An entry wrapper plus an exit semaphore can implement timed join on an RTOS that has no join, and can meet the current contract | Not measured | S2 conformance test. S4 reruns the event and IPC lifetime suites |
| A3 | Zeplod Kconfig, with the Zephyr glue removed, can be parsed by kconfiglib and can emit equivalent macros | Not measured | Prototype script in the first S4 package |
| A4 | The `k_poll` use can be matched by peek inside the port or by a built-in counting semaphore | Not measured | S2 checks the path the second RTOS actually takes. The built-in semaphore path also runs the same conformance tests on Zephyr through the `src/osal/common/` reference implementation |
| A5 | Tick-resolution differences do not break the 500 ms join, 100 ms poll, and 1 ms sleep contracts | Not measured. Default ticks were not checked one by one | S2 conformance tests. The rounding rule is in the section 4.4 common rules |
| A6 | Zephyr 4.3.0 `k_timer` expiry runs in the system-clock ISR | Checked against official docs: the expiry function runs from the system clock interrupt handler. The page found was the main branch, not a word-for-word check of the 4.3.0 tag | The Zephyr port passes through and is unaffected |
| A7 | The seven suspended creates can be matched, on an RTOS that starts threads immediately, by an entry wrapper or by delayed create, including behavior before `start` | Not measured | S2 test: create suspended, set the name, start, join |
| A8 | When `join` returns 0, the joined thread no longer touches its stack or control block. Otherwise recreating the thread immediately after join corrupts the stack | Inferred, not measured: giving the exit semaphore can preempt immediately | S2 test: recreate on the same thread object immediately after join, 1000 times |

### 2.6 Facts that help or hurt portability

Helpful facts keep the port thin.

- Thread lifetime is already portable: an atomic shutdown flag plus a dummy message, bounded join, no abort on failure (Chinese thread-service lifecycle document, lines 22-25; `tests/LIFECYCLE_CONTRACTS.md:45-49`).
- Timer expiry callbacks already follow ISR rules. ISR publish is "slab only, no heap, no lock".
- Kernel call sites are concentrated, about 47 functions. Logging uses four level macros.

Harmful facts set the size of S3.

- Public headers embed kernel objects and stacks by value. `ipc_service_t` is the heaviest (`include/zeplod/ipc_service.h:115-229`).
- Configuration, logging, atomics, and tests are much larger than the kernel API surface.
- `k_poll` and delayable work are Zephyr-specific.
- Code assumes zero-initialized kernel objects and a numeric priority direction.
- Six files mix neutral code and platform code: `src/services/sys_watchdog.c`, `sys_diag.c`, `sys_memory.c`, `sys_log.c`, `src/app/app_kv.c`, and `src/app/app_main.c`.
- Six pseudo `CONFIG` macros are used but defined in no Kconfig: `CONFIG_EVENT_DEBUG_TRACK_COUNT`, `CONFIG_EVENT_QUEUE_HIGH_WATERMARK`, `CONFIG_EVENT_SYSTEM_LOG_MINIMAL`, `CONFIG_MODULE_MAX_EVENT_SUBSCRIPTIONS`, `CONFIG_MODULE_MANAGER_COMPAT_NO_AUTO_INIT`, and `CONFIG_SYS_MEMORY_DEBUG` (`include/zeplod/sys_memory.h`). `CONFIG_APPLICATION_INIT` appears only in a comment (`src/modules/ipc_service/ipc_service_example.c:281`). These seven are existing issues. S3 records them and does not fix them in passing. The boundary script exempts the first six (D15).

## 3. Target RTOS capability comparison

### 3.1 Capability matrix

Table 4 compares six RTOSes against the semantics in section 2.2.

**Table 4. RTOS capabilities**

| Capability | Zephyr 4.3.0 | FreeRTOS-Kernel V11.3.3 | RT-Thread v5.3.0 | CMSIS-RTX5 5.9.1 | ThreadX 6.5.2 | NuttX 13.1.1 |
| --- | --- | --- | --- | --- | --- | --- |
| License | Apache-2.0 | MIT | Apache-2.0 | Apache-2.0 | MIT | Apache-2.0 |
| Priority direction | smaller = higher | larger = higher | smaller = higher | larger = higher | smaller = higher | larger = higher |
| Fully static allocation | native | needs `configSUPPORT_STATIC_ALLOCATION` | native `rt_*_init` family | attribute block passes `cb_mem` and `stack_mem` | native `tx_*_create` | stack size is a create argument; no API was found for a user-supplied TCB |
| Priority-inheriting mutex | native | native | native | needs `osMutexPrioInherit` | needs `TX_INHERIT`; mutex may recurse | `nxmutex` by default |
| ISR enqueue | `k_msgq_put` | `xQueueSendFromISR` | `rt_mq_send` | `osMessageQueuePut`, timeout must be 0 | `tx_queue_send`, only `TX_NO_WAIT` | unverified |
| Per-message queue limit | no limit found | no limit found | no limit found | no limit found | 16 words of 32 bits | unverified |
| Purge queue | `k_msgq_purge` | `xQueueReset` | `rt_mq_control(RT_IPC_CMD_RESET)` | `osMessageQueueReset` | `tx_queue_flush` | no flush or reset API |
| Wait until non-empty without consuming | `k_poll` | `xQueuePeek` | no peek API | none | none | unverified |
| Timed join | native | no join | no join | join without a timeout | no join | `pthread_join` without a timeout |
| Software-timer callback context | clock ISR (see A6) | timer daemon task | clock ISR by default; soft-timer thread | timer thread or interrupt | system timer thread by default; can be configured into an ISR | not fully verified |
| Fixed-block pool | `k_mem_slab` | none | `rt_mp` | `osMemoryPool` | `tx_block_pool` | mempool |
| Atomics | `atomic_*` | `atomic.h` | `rtatomic.h` | none at the OS layer | none | `atomic_*` |
| Interrupt lock that returns a key | `irq_lock` | port-level `portSET_INTERRUPT_MASK` | `rt_hw_interrupt_disable` | no RTOS2 API; CMSIS-Core intrinsic | `tx_interrupt_control` | `enter_critical_section` |
| ISR check | `k_is_in_isr` | no single API; defined by the port | `rt_interrupt_get_nest` | no RTOS2 API; CMSIS-Core intrinsic | no public API found | `up_interrupt_context` |
| Delayable work | `k_work` | none | `rt_workqueue` | none | none | `work_queue` |
| Linker-section auto init | `SYS_INIT` | none | `INIT_xxx_EXPORT` | none | none | none |
| Configuration | Kconfig | `FreeRTOSConfig.h` | Kconfig | `RTX_Config.h` | `tx_user.h` | Kconfig |
| Official build | CMake + west | CMake | SCons, can emit a CMake project | no CMake | CMake | Make primarily, plus CMake whose maturity was not verified |
| Built-in shell and log | yes | none | finsh and ulog | none | none found | NSH and syslog |
| Host simulation | native_sim | POSIX and MSVC-MinGW ports | simulator and QEMU BSP | unverified | Linux port exists | `sim` board |
| Official tests | ztest and twister | CMock | utest | CMSIS-RTOS Validation | unverified | ostest, cmocka, unity |

### 3.2 Conclusions from the matrix

Six conclusions change the OSAL contract.

1. **Priority direction splits three against three.** Zephyr, RT-Thread, and ThreadX treat a smaller number as higher priority. FreeRTOS, RTX5, and NuttX do the opposite. The framework writes only a logical priority. The port maps it.
2. **Only Zephyr has native timed join.** Of the five candidates, two have join without a timeout and three have no join. OSAL must ship its own join wrapper and must not depend on a forced abort.
3. **Waiting for a non-empty queue, and purging a queue, are not universal.** Only Zephyr and FreeRTOS have the wait natively. NuttX has no purge. Each port implements an equivalent, or common code fills the gap.
4. **Timer callback context is not uniform.** Both ISR and timer-thread contexts exist. Official guidance agrees the callback must not block. The OSAL contract takes the stricter rule: write callbacks as if they were in an ISR.
5. **ThreadX limits one queue message to 64 bytes.** If a framework message is larger, the ThreadX port must implement the queue itself.
6. **Surrounding facilities differ more than the kernel.** Auto-init, configuration, shell, logging, and host simulation differ on all six RTOSes. That is most of the porting work.

### 3.3 How the facts were checked

- The Zephyr column comes from how this repository calls the kernel.
- The FreeRTOS and RT-Thread columns were checked against official repositories at fixed tags: FreeRTOS-Kernel V11.3.3 and rt-thread v5.3.0, from `include/`, `src/`, and `documentation/` of github.com/FreeRTOS/FreeRTOS-Kernel and github.com/RT-Thread/rt-thread.
- The CMSIS-RTX5, ThreadX, and NuttX columns were checked against official documents and fixed-tag sources: RTX5 pack v5.9.1 and CMSIS_6 v6.4.0, ThreadX v6.5.2.202603b, and nuttx-13.1.1, from arm-software.github.io/CMSIS_6, arm-software.github.io/CMSIS-RTX, threadx.io, nuttx.apache.org/docs, and the matching GitHub repositories.
- A research pass did that checking. The controller did not re-check every row. Entries marked unverified, or "not found", are not design evidence. The matching port must re-check them before work starts.

## 4. Design

### 4.1 Layers and directories

```text
Application and business modules    src/app, src/modules/*            include only <zeplod/*.h>
-----------------------------------------------------------------------------------------------
Framework core and services         src/core, src/data_bus,
                                    src/modules/{ipc_service,...},
                                    src/services                    include only <zeplod/zepl_os/*.h>
-----------------------------------------------------------------------------------------------
ZEPLOD OSAL                         include/zeplod/zepl_os/          one API, RTOS-neutral
-----------------------------------------------------------------------------------------------
port implementation                 src/osal/port/<rtos>/            one directory per RTOS
                                    src/osal/common/                 shared code for missing native features
-----------------------------------------------------------------------------------------------
Platform-service backends           shell, key-value, fault hook,    on demand, as hooks or whitelist files
                                    watchdog, reboot, network, OTA
```

Directory layout:

```text
include/zeplod/zepl_os/      public API headers
  zepl_os.h                  umbrella. Framework code includes only this
  zepl_os_types.h            timeout, status, handle types
  zepl_os_thread.h  zepl_os_sync.h  zepl_os_msgq.h  zepl_os_mem.h
  zepl_os_timer.h   zepl_os_time.h   zepl_os_atomic.h zepl_os_isr.h
  zepl_os_init.h    zepl_os_dwork.h  (optional)
  zepl_os_cfg.h     zepl_os_log.h    zepl_os_assert.h zepl_os_util.h
  port/zepl_os_port.h        port selector
  port/zephyr/               Zephyr aliases and inline passthrough
src/osal/
  common/                    join wrapper, slab, delayable work, and other shared code
  port/zephyr/               Zephyr port. Headers only, no .c
tests/osal/                  OSAL conformance tests, run on every port
ports/<rtos>/                non-Zephyr build entry, sample config, board glue
```

The neutral set is what the boundary gate scans. It must have zero direct Zephyr dependencies.

- `src/core/**`, `src/data_bus/**`, `src/osal/common/**`, and top-level files of `src/osal/`.
- Under `src/modules/`, files in ipc_service, module_manager, recovery, feature_gate, provisioning, connectivity, ota, factory, and remote_ops that are not on the whitelist.
- `src/services/**` and `src/app/**`, except whitelist files.
- `src/modules_examples/example_module_{a,b,ipc,multi_dep}.c`.
- Every public header under `include/zeplod/**` except `include/zeplod/zepl_os/port/zephyr/**`.
- `tests/**` except `tests/compat/**`.

The platform-file whitelist may use Zephyr APIs. Registration is per file in the boundary script: a file is entirely neutral or entirely platform. There is no section-level registration. At the end of S3 wave 2e the list is:

- Shell, whole file: `src/app/app_shell.c`, `src/app/app_version.c`, `src/modules/connectivity/connectivity_shell.c`, `src/modules/factory/factory_mode_shell.c`, `src/modules/provisioning/provisioning_shell.c`, `src/modules/remote_ops/remote_ops_shell.c`, and the shell command file split out of `src/services/sys_diag.c`.
- Storage and OTA: the settings backend split out of `src/app/app_kv.c`, `src/modules/ota/ota_transport_mcuboot.c`, and `ota_transport_mcumgr_smp.c`.
- Network backends: `connectivity_backend_wifi.c`, `connectivity_backend_ethernet.c`, `connectivity_backend_cellular.c`.
- Drivers and devicetree: the hardware path split out of `src/services/sys_watchdog.c`, `src/modules_examples/example_module_gpio.c`, and `example_module_uart.c`.
- Console output: the output files split out of `src/services/sys_log.c`, `src/services/sys_memory.c` (the 10 `printk` dump sites), and `src/app/app_main.c` (banner).

The six mixed files in section 2.6 are split in wave 2e into a neutral body plus a `*_zephyr.c` beside it. The neutral body calls the platform implementation through the hooks in section 4.11. File-level registration is what lets the script decide automatically (D13).

The two Zephyr port directories, `include/zeplod/zepl_os/port/zephyr/**` and `src/osal/port/zephyr/**`, are the Zephyr implementation of OSAL. They include Zephyr headers by nature and are **not** in the neutral set. The script scans only C/H files, and only the neutral set minus the whitelist.

### 4.2 Names

The API prefix is `zepl_os_`, in the same framework-internal namespace as `zepl_lock_*` and `zepl_state_machine_*`, distinct from application-facing `sys_*` and `event_*`. Types are `zepl_os_<object>_t`. Macros are `ZEPL_OS_*`. The init macro is `ZEPL_INIT_DEFINE`. Shared platform macros are `ZEPL_IS_ENABLED`, `ZEPL_ASSERT`, `ZEPL_BUILD_ASSERT`, and `ZEPL_LOG_*`. The directory name stays `osal` so it matches the word OSAL in the documents.

### 4.3 Shape of the Zephyr port

The Zephyr port does two things: type aliases and inline passthrough.

```c
typedef struct k_mutex zepl_os_mutex_t;
typedef k_timeout_t   zepl_os_timeout_t;
typedef atomic_t      zepl_os_atomic_t;

static inline int zepl_os_mutex_lock(zepl_os_mutex_t* m, zepl_os_timeout_t t) {
    return k_mutex_lock(m, t);
}
```

Public structure layout does not change. Code compiled for Zephyr matches the pre-migration code. An existing application that calls Zephyr APIs on these fields still compiles. The cost is that the Zephyr port's structures differ from other ports. Shared implementations (join wrapper, slab, and so on) are not compiled into the Zephyr product build. They run as a reference implementation on Zephyr against the same conformance tests (S2, OSAL-021). That tradeoff is D3. `src/osal/port/zephyr/` contains only the kernel OSAL aliases and passthrough. Zephyr implementations of platform services stay in the business tree and are whitelisted per file.

### 4.4 OSAL API contract

Nine common rules:

- The timeout type is `zepl_os_timeout_t`. Construct it only with `ZEPL_OS_NO_WAIT`, `ZEPL_OS_FOREVER`, `ZEPL_OS_MS(n)`, or `ZEPL_OS_SEC(n)`. Compare with `ZEPL_OS_TIMEOUT_EQ`. Do not do arithmetic on it.
- Return 0 for success and a negative errno for failure. `-EAGAIN` means timeout or not available yet. `-ENOMEM` means out of memory. `-EINVAL` means a bad argument. `-ENOTSUP` means this port lacks the capability. `zepl_os_types.h` must `#include <errno.h>` first, then provide `#ifndef` numeric fallbacks for `-ENOMSG`, `-EDEADLK`, `-ENOTSUP`, `-ECANCELED`, `-EALREADY`, and `-ESHUTDOWN` when they are missing, using values outside the host libc errno range so MSVC/MinGW and embedded C libraries agree. FreeRTOS and RT-Thread ports map native statuses, including `rt_err_t`, onto this same negative errno set.
- Context is thread (T) or ISR (I). APIs with the `_from_isr` suffix (`zepl_os_sem_give_from_isr`, `zepl_os_msgq_put_from_isr`) are **T/I and non-blocking**: legal in a hard ISR, in thread context, and in a software-timer thread callback such as the FreeRTOS timer daemon. The FreeRTOS port switches internally on `zepl_os_is_in_isr()` between the `FromISR` API and the ordinary API with a zero timeout. Zephyr and RT-Thread pass the call through. APIs not marked ISR are thread context only.
- Symmetric deinit APIs `zepl_os_{thread,mutex,sem,msgq,timer}_deinit()` release kernel-object registration before a repeated global or module `init`, or before destroy. On Zephyr they are empty `static inline` functions (zero cost). The RT-Thread port calls the matching `rt_*_detach`. The FreeRTOS port calls the matching `Delete` or cleanup. **All five `zepl_os_*_deinit()` functions must be safe no-ops on an all-zero, never-initialized control block** and return success. S2 OSAL-021 measures that.
- Stack sizes are in bytes.
- A non-zero timeout rounds up to at least one tick. At any tick rate it is not equivalent to `ZEPL_OS_NO_WAIT`.
- Except for the Zephyr port, ports target a single core. SMP is outside S0 through S5a.
- `ZEPL_OS_TIMER_RUNS_IN_ISR` is a compile-time capability macro: 1 when the timer expiry callback runs in a hard ISR (Zephyr), 0 on FreeRTOS, and the `RT_USING_TIMER_SOFT` value on RT-Thread. Whatever the value, framework timer callbacks follow the strictest rule: no blocking and no mutex. Tests use the macro only when they need to know whether they are in an ISR.
- `zepl_os_atomic_t` is at least 32 bits, and its alignment is the port's responsibility. `zepl_os_atomic_cas` takes the old value by value and does not write it back, matching every current call site.

On Zephyr every type below is an alias of the matching kernel type.

- Thread control block `zepl_os_thread_t` (`struct k_thread`). Thread id `zepl_os_thread_id_t` (`k_tid_t`; FreeRTOS `TaskHandle_t`; RT-Thread `rt_thread_t`). Stack `zepl_os_stack_t` (`k_thread_stack_t`). Compare identities with `zepl_os_thread_get_id(t)` and `zepl_os_thread_self()`, so `main` or another native thread that Zeplod did not create can still take part in `lock_order`, `ipc_service`, and `sys_watchdog` without wrapping a `zepl_os_thread_t`.
- Mutex `zepl_os_mutex_t`, semaphore `zepl_os_sem_t`, spinlock `zepl_os_spinlock_t` and its key `zepl_os_spinlock_key_t`, interrupt-lock key `zepl_os_irq_key_t`.
- Message queue `zepl_os_msgq_t` and attributes `zepl_os_msgq_attrs_t`, fixed-block pool `zepl_os_slab_t`, timer `zepl_os_timer_t`.
- Timeout `zepl_os_timeout_t`, deadline `zepl_os_deadline_t` (`k_timepoint_t`).
- Atomic `zepl_os_atomic_t` and `zepl_os_atomic_val_t`.
- Optional delayable work `zepl_os_work_t`, `zepl_os_dwork_t`, `zepl_os_workq_t`, and `typedef void (*zepl_os_dwork_fn_t)(zepl_os_work_t *work)`.

Tables 5 through 11 are the whole interface. Counts: table 5 (9), table 6 (14), table 7 (9), table 8 (6), table 9 (12), table 10 (14), **64** functions in total, including the five `deinit` functions and `thread_get_id`. Table 11 adds 5 optional delayable-work functions.

**Table 5. Threads, `zepl_os_thread.h`**

| API | Context | Contract |
| --- | --- | --- |
| `zepl_os_thread_create(t, stack, stack_size, entry, arg, prio, delay)` | T | Returns `zepl_os_thread_id_t`, or `NULL` on failure. `entry` is `zepl_os_thread_entry_t` (`void (*)(void *arg)`). The Zephyr port bridges the three-argument `k_thread_entry_t` with one `static` trampoline. Do not cast the function pointer. `delay` of `ZEPL_OS_FOREVER` creates the thread suspended. `prio` is a logical priority. A smaller value is higher priority |
| `zepl_os_thread_start(t)` | T | Start a suspended thread |
| `zepl_os_thread_join(t, timeout)` | T | Returns 0 after the thread exits. Join may be repeated. After 0, the joined thread no longer touches its stack or control block. The control block may be reused or `deinit` immediately. Timeout is `-EAGAIN`. Joining oneself is `-EDEADLK`. No promise of forced termination |
| `zepl_os_thread_deinit(t)` | T | Drops the exit semaphore and kernel-object registration of a joined thread. An all-zero, never-created object is a safe no-op (empty `static inline` on Zephyr) |
| `zepl_os_thread_get_id(t)`, `zepl_os_thread_self()` | T | Return `zepl_os_thread_id_t`. `main` and other native threads also get an id that can be compared. `thread_get_id` on a control block that was never created or was already `deinit` must not equal `thread_self()` of any live thread (FreeRTOS and RT-Thread return `NULL`; Zephyr passes through `(k_tid_t)t`). Callers must gate with `created` or `started` before handing the id to an external monitor API |
| `zepl_os_thread_set_name(t, name)` | T | A port with no names returns `-ENOTSUP` |
| `zepl_os_thread_yield()`, `zepl_os_thread_sleep(timeout)` | T | Yield. Sleep for a timeout |
| `ZEPL_OS_STACK_DEFINE(name, size)`, `ZEPL_OS_STACK_ARRAY_DEFINE(name, count, size)`, `ZEPL_OS_STACK_SIZEOF(name)` | — | Static stack and stack array, and the size in bytes. Match `K_THREAD_STACK_DEFINE`, `K_THREAD_STACK_ARRAY_DEFINE`, and `K_THREAD_STACK_SIZEOF` |
| `ZEPL_OS_KSTACK_MEMBER(name, size)`, `ZEPL_OS_KSTACK_SIZEOF(name)` | — | Stack member embedded in a struct, and its size in bytes. Match `K_KERNEL_STACK_MEMBER` and `K_KERNEL_STACK_SIZEOF`. Other ports map both macro families onto one aligned array. Use them in pairs. Do not cross them: `STACK_DEFINE` with `STACK_SIZEOF`, `KSTACK_MEMBER` with `KSTACK_SIZEOF`. Pass that macro's value as `stack_size` to `zepl_os_thread_create`. Why both families stay is D12 |

**Table 6. Synchronization, `zepl_os_sync.h`**

| API | Context | Contract |
| --- | --- | --- |
| `zepl_os_mutex_init(m)`, `zepl_os_mutex_deinit(m)`, `zepl_os_mutex_lock(m, timeout)`, `zepl_os_mutex_unlock(m)` | T | Priority inheritance. Not recursive. Timeout is `-EAGAIN`. `deinit` and do not `memset` while the lock is held, before destroy or recreate |
| `ZEPL_OS_MUTEX_DEFINE(name)` | — | Statically initialized mutex |
| `ZEPL_OS_SEM_DEFINE(name, initial, max)` | — | Statically initialized semaphore. Matches `K_SEM_DEFINE` |
| `zepl_os_sem_init(s, initial, max)`, `zepl_os_sem_deinit(s)`, `zepl_os_sem_give(s)`, `zepl_os_sem_give_from_isr(s)`, `zepl_os_sem_take(s, timeout)`, `zepl_os_sem_reset(s)` | init, deinit, give, reset, and take are T; `give_from_isr` is T/I | `ZEPL_OS_SEM_MAX_LIMIT` means no ceiling. take returns `-EAGAIN` both when the count is zero and on timeout. `give_from_isr` is non-blocking in a thread, a timer task, and an ISR |
| `zepl_os_spin_lock(sl)`, `zepl_os_spin_unlock(sl, key)` | T/I | Short critical section. Returns and restores a key. Not recursive |
| `zepl_os_irq_lock()`, `zepl_os_irq_unlock(key)` | T/I | Mask interrupts and restore. Only for a small amount of data shared with an ISR |

**Table 7. Message queue, `zepl_os_msgq.h`**

| API | Context | Contract |
| --- | --- | --- |
| `zepl_os_msgq_init(q, storage, storage_size, msg_size, max_msgs)`, `zepl_os_msgq_deinit(q)` | T | The caller provides storage. Size it with `ZEPL_OS_MSGQ_STORAGE_SIZE(msg_size, count)`, which must be an integer constant expression and sizes only the buffer itself. On RT-Thread it includes the per-message `struct rt_mq_message` pointer header and alignment padding. The built-in notify object counts toward `sizeof(zepl_os_msgq_t)`. If `msg_size` exceeds the port limit `ZEPL_OS_MSGQ_MAX_MSG_SIZE`, compilation fails |
| `zepl_os_msgq_put(q, data, timeout)` | T | Immediate failure is `-ENOMSG`. Still full after waiting is `-EAGAIN` |
| `zepl_os_msgq_put_from_isr(q, data)` | T/I | Never blocks. Full is `-ENOMSG`. Safe in an ISR and in a timer-task callback |
| `zepl_os_msgq_get(q, data, timeout)` | T | Empty and not waiting is `-ENOMSG`. Still empty after waiting is `-EAGAIN` |
| `zepl_os_msgq_purge(q)` | T | Drops unread messages and resets the built-in notify semaphore so it matches the empty queue. What happens to a sender that is waiting is a known port difference |
| `zepl_os_msgq_num_used_get(q)`, `zepl_os_msgq_get_attrs(q, attrs)` | T/I | Current message count. `attrs` is `zepl_os_msgq_attrs_t` and snapshots message size, capacity, and used count |
| `zepl_os_msgq_wait_data(q, timeout)` | T | Waits only. Does not consume. 0 means data appeared during the wait. The caller must retry `get` and trust that result. Timeout is `-EAGAIN`. The Zephyr port uses `k_poll`. The FreeRTOS port uses `xQueuePeek`. An RTOS with no peek (RT-Thread) keeps a **binary notify semaphore (max = 1) plus a non-empty recheck** inside `zepl_os_msgq_t`. After a successful `put` or `put_from_isr`, `give` the binary semaphore (it saturates at 1). `wait_data` returns 0 immediately when `num_used_get(q) > 0`. Otherwise it `sem_take(notify_sem, timeout)` and **does not give the count back**. The caller loops on `get`. `purge` calls `sem_reset(notify_sem)`. This removes the livelock of a leaked counting semaphore, and it does not take a message and put it back |

**Table 8. Memory, `zepl_os_mem.h`**

| API | Context | Contract |
| --- | --- | --- |
| `ZEPL_OS_SLAB_DEFINE(name, block_size, count, align)` | — | Static fixed-block pool. All 15 current `align` values are `sizeof(void*)` |
| `zepl_os_slab_alloc(s, &block, timeout)` | T/I | ISR context must pass `ZEPL_OS_NO_WAIT`. No free block is `-ENOMEM`. Still none after waiting is `-EAGAIN` |
| `zepl_os_slab_free(s, block)` | T/I | Returns a `void *block`. Same shape as Zephyr `k_mem_slab_free(s, block)` and the current call sites |
| `zepl_os_slab_num_used_get(s)`, `zepl_os_slab_num_free_get(s)` | T | Counts |
| `zepl_os_heap_alloc(size)`, `zepl_os_heap_free(p)` | T | Variable-length allocation. Forbidden in an ISR |

**Table 9. Timer and time, `zepl_os_timer.h` and `zepl_os_time.h`**

| API | Context | Contract |
| --- | --- | --- |
| `zepl_os_timer_init(t, expiry_fn, stop_fn)`, `zepl_os_timer_deinit(t)` | T | Same three arguments as `k_timer_init`. `stop` and `deinit` before recreate or destroy |
| `zepl_os_timer_start(t, duration, period)`, `zepl_os_timer_stop(t)` | T | Arguments are timeouts. The expiry callback may run in an ISR or on a timer thread and may call only non-blocking and `_from_isr` primitives. On a command-queue timer such as FreeRTOS, `zepl_os_timer_stop` may take effect asynchronously. A caller that waits for an in-flight callback to finish (`event_timer.c:457-460,657-660`) must `zepl_os_thread_sleep(ZEPL_OS_MS(1))` when `ZEPL_OS_TIMER_RUNS_IN_ISR == 0`, so a lower-priority timer thread can run, and must keep the old `busy_wait(50)` fast path when the macro is 1 |
| `zepl_os_uptime_get()`, `zepl_os_uptime_get_32()` | T/I | Milliseconds, monotonic |
| `zepl_os_deadline_calc(timeout)`, `zepl_os_deadline_timeout(d)`, `zepl_os_deadline_expired(d)` | T | Absolute deadline. Replaces `sys_timepoint_*` |
| `zepl_os_cycle_get_64()`, `zepl_os_hw_cycles_per_sec()`, `zepl_os_busy_wait(us)` | optional | Gated at compile time by `ZEPL_OS_HAS_CYCLE64` and `ZEPL_OS_HAS_BUSY_WAIT`. Without the capability, callers use the fallback and latency stats use uptime |

**Table 10. Atomics, ISR, init, config, log, and utilities**

Headers: `zepl_os_atomic.h`, `zepl_os_isr.h`, `zepl_os_init.h`, `zepl_os_cfg.h`, `zepl_os_log.h`, `zepl_os_assert.h`, `zepl_os_util.h`.

| API | Context | Contract |
| --- | --- | --- |
| `zepl_os_atomic_get`, `set`, `inc`, `dec`, `add`, `clear` | T/I | Same shape as Zephyr `atomic_*`. The full name is `zepl_os_atomic_<op>` |
| `zepl_os_atomic_cas(target, old_val, new_val)` | T/I | Old value is passed by value and is not written back. Success returns `true`. Same shape as Zephyr `atomic_cas` and all 19 call sites |
| `zepl_os_atomic_test_and_set_bit`, `zepl_os_atomic_clear_bit` | T/I | Bit operations. If the port atomic library (FreeRTOS `atomic.h`) has only word `CompareAndSwap` and no single-bit API, the port implements the bit with a word CAS loop |
| `zepl_os_is_in_isr()` | T/I | ISR check |
| `ZEPL_INIT_DEFINE(fn, prio)` | — | On Zephyr this is `SYS_INIT(fn, POST_KERNEL, prio)`. Other ports register an init table. A smaller `prio` runs first |
| `ZEPL_OS_ALIGNED(n)`, `ZEPL_OS_NOINIT` | — | Alignment and retained-RAM storage. Match `__aligned` and `__noinit`. For a type alignment, prefer C11 `_Alignof(T)` over the GCC extension `__alignof__`. `ZEPL_OS_NOINIT` places the object in `.noinit` when the link script has that section, and is an empty attribute on host simulation with no custom link script. S3 removes `<zephyr/linker/sections.h>` from `sys_fault_dump.c:19` |
| `ZEPL_IS_ENABLED(x)`, `ZEPL_BUILD_ASSERT(cond, msg)`, `ZEPL_ASSERT(cond, msg)`, `ZEPL_ASSERT_NO_MSG(cond)` | — | Config test and asserts. On Zephyr they pass through `IS_ENABLED`, `BUILD_ASSERT`, `__ASSERT`, and `__ASSERT_NO_MSG` |
| `ZEPL_LOG_MODULE_REGISTER(name, level)`, `ZEPL_LOG_MODULE_DECLARE(name, level)`, `ZEPL_LOG_LEVEL_ERR`, `ZEPL_LOG_LEVEL_WRN`, `ZEPL_LOG_LEVEL_INF`, `ZEPL_LOG_LEVEL_DBG`, and `ZEPL_LOG_*` | — | Log macros and level constants. See section 4.7 |
| `ZEPL_ARG_UNUSED(x)`, `ZEPL_ARRAY_SIZE(a)`, `ZEPL_CONTAINER_OF(ptr, type, field)`, `ZEPL_MIN(a, b)`, `ZEPL_MAX(a, b)`, `ZEPL_BIT(n)`, `ZEPL_OS_ATOMIC_INIT(v)` | — | Utilities. On Zephyr they pass through `ARG_UNUSED`, `ARRAY_SIZE`, `CONTAINER_OF`, `MIN`, `MAX`, `BIT`, and `ATOMIC_INIT` |
| `zepl_os_get_le16(p)`, `zepl_os_get_le32(p)`, `zepl_os_put_le16(p, v)`, `zepl_os_put_le32(p, v)` | — | Little-endian load and store. Match `sys_get_le*` and `sys_put_le*` |

**Table 11. Delayable work, `zepl_os_dwork.h` (optional)**

| API | Context | Contract |
| --- | --- | --- |
| `zepl_os_workq_start(wq, stack, size, prio, name)` | T | Start a private work-queue thread |
| `zepl_os_dwork_init(dw, fn)`, `zepl_os_dwork_schedule(dw, delay)` | T | `fn` is `zepl_os_dwork_fn_t`, that is `void (*)(zepl_os_work_t *work)`. Submit to the system work queue for later execution |
| `zepl_os_dwork_reschedule(wq, dw, delay)` | T | Submit to a private work queue. A repeated schedule of the same item keeps only the last one |
| `zepl_os_dwork_cancel_sync(dw)` | T | Cancel and wait until an in-flight handler returns. The port owns the synchronization object. Do not call this from that work-queue thread |

Only the connectivity module uses delayable work, both `k_work_schedule` and `k_work_reschedule_for_queue` (`src/modules/connectivity/connectivity_module.c:215-217`). The Zephyr port passes through `k_work`. Optional capabilities are Kconfig symbols. Each port's Kconfig fragment declares a symbol such as `ZEPL_OS_HAS_DWORK`. Module options `depends on` it. A port without the capability cannot select the connectivity module (D6).

### 4.5 Hard portability rules

These five rules are distilled from section 2.2. They go into OSAL header comments and the porting guide. The boundary script and the review checklist follow them.

1. Threads exit only cooperatively: set a shutdown flag, wake the blocking point, bounded join. OSAL does not promise a portable forced abort.
2. Timer expiry callbacks follow the strictest non-blocking rule (no blocking, no mutex) and do not assume they are in a hard ISR. Work that needs a thread goes to a service thread. Publishing from a timer or ISR path must call `event_publish_from_isr()` and reach the lock-free enqueue branch.
3. An ISR path must not allocate from the heap, take a mutex, or block. Publish only through `event_publish_from_isr()`. `_from_isr` primitives must be safe both in a hard ISR and in a timer-task context.
4. Kernel objects are explicitly initialized or statically initialized with `ZEPL_OS_*_DEFINE`. Do not lock a mutex that is only BSS-zeroed. Do not `memset` or `init` again a struct that holds an initialized kernel object before unlock and `zepl_os_*_deinit()`.
5. Do not do arithmetic on timeouts. Write only Kconfig logical priority values.

### 4.6 Configuration

`zepl_os_cfg.h` is the only configuration entry. It does four things.

1. It pulls in platform configuration. On Zephyr that is `<zephyr/autoconf.h>`. Elsewhere it is `zepl_autoconf.h` generated from Kconfig. Framework code keeps the existing `CONFIG_*` names.
2. It provides `ZEPL_IS_ENABLED`, `ZEPL_BUILD_ASSERT`, and `ZEPL_ASSERT`. On Zephyr they alias `IS_ENABLED`, `BUILD_ASSERT`, and `__ASSERT`.
3. Zephyr `CONFIG_*` symbols referenced directly from the neutral set become Zeplod capability macros, with each port supplying the value. A read-only prototype found 9 of them. They are handled in three ways.
   - Four become capability macros: `CONFIG_64BIT` becomes `ZEPL_CFG_64BIT` (`include/zeplod/event_system.h`), `CONFIG_DEBUG` becomes `ZEPL_CFG_DEBUG` (`src/services/sys_watchdog.c`), `CONFIG_THREAD_NAME` becomes `ZEPL_OS_HAS_THREAD_NAME`, and `CONFIG_MCUBOOT_IMG_MANAGER` becomes `ZEPL_HAS_MCUBOOT`.
   - Three platform parameters keep the same name and are provided by each port's Kconfig fragment: `CONFIG_SYS_CLOCK_TICKS_PER_SEC`, `CONFIG_MAIN_STACK_SIZE`, and `CONFIG_HEAP_MEM_POOL_SIZE`. They appear only in `include/zeplod/app_config.h`.
   - Two appear only in files that will be split: `CONFIG_SHELL` (the shell part of `src/services/sys_diag.c`) and `CONFIG_SEGGER_RTT` (the output part of `src/services/sys_log.c`). After the split they stay in the platform file.

   `CONFIG_WATCHDOG` is not in this list. Root `Kconfig:685` already declares `config WATCHDOG`. It merges with the Zephyr symbol of the same name and is already a Zeplod-visible switch. `src/services/sys_watchdog.c` and `tests/test_sys_watchdog.c` keep using it. No extra capability macro is required.
4. Port capability symbols become compile-time macros. Each port Kconfig fragment declares bool symbols such as `ZEPL_OS_HAS_DWORK`. `zepl_os_cfg.h` maps them to macros of the same name, following the existing `APP_CONFIG_*` pattern. Every `ZEPL_OS_HAS_*` in this document means that set.

Kconfig stays the non-Zephyr configuration entry because `conf/` already has 27 fragments and matching documents. A second default set would drift. Seven Kconfig files reference 21 Zephyr symbols: five `select` lines become port conditions, and the other `depends on` lines depend on port capability symbols, so those options are not silently disabled off Zephyr. That needs a prototype (A3).

### 4.7 Logging

`ZEPL_LOG_MODULE_REGISTER(name, level)`, `ZEPL_LOG_MODULE_DECLARE(name, level)`, and the four output macros `ZEPL_LOG_INF`, `ZEPL_LOG_WRN`, `ZEPL_LOG_ERR`, and `ZEPL_LOG_DBG`. `SYS_LOG_HEXDUMP_*` belongs to `include/zeplod/sys_log.h` and does not depend on Zephyr `LOG_HEXDUMP_*`. The `level` argument stays, because 59 existing registrations use 6 different level expressions (table 2). The name-only form matches the one registration in `src/` with no level (`src/modules/ipc_service/ipc_service_example.c:35`) and 20 in `tests/`. On Zephyr it expands to the one-argument `LOG_MODULE_REGISTER(name)`. Other platforms use the global default level. Level constants `ZEPL_LOG_LEVEL_ERR`, `ZEPL_LOG_LEVEL_WRN`, `ZEPL_LOG_LEVEL_INF`, and `ZEPL_LOG_LEVEL_DBG` match the Zephyr constants (`LOG_LEVEL_WRN` appears once, at `src/core/lock_order.c:30`). On Zephyr the macros expand to the matching `LOG_*` and behavior does not change. Other platforms filter at compile time per module and call the port's `zepl_os_log_output()`. That output must be callable from an ISR and must not block, because the ISR publish path logs (`src/data_bus/data_bus_channel.c:649`). `sys_log` stays its own channel.

### 4.8 Initialization

All 31 `SYS_INIT` sites are `POST_KERNEL` plus `APP_INIT_PRIO_*`. One layer sorted by priority is equivalent. `ZEPL_INIT_DEFINE` passes through on Zephyr. Other ports provide an init table executed in ascending `prio`, and `zepl_start()` as the boot entry. `APP_INIT_PRIO_*` names do not change.

### 4.9 Tests

Two steps. S1 introduces `tests/compat/zepl_test.h`. On Zephyr it only includes `<zephyr/ztest.h>`. New `tests/osal/` uses it from the start. S3 wave 2f renames kernel calls in tests to OSAL names and replaces 39 `#include <zephyr/ztest.h>` lines with `#include <zepl_test.h>`. `tests/compat/` is not in the neutral set, so after 2f `tests/` has no Zephyr header and `--goal` can reach zero. S4 implements `tests/compat/` for non-Zephyr platforms, covering `ZTEST`, `ZTEST_SUITE`, `zassert_*`, and `ztest_wait_*`, so the same test sources run on every port.

### 4.10 Build

The Zephyr build stays as it is. Non-Zephyr platforms build Zeplod as a library. Module `CMakeLists` files take the target name from `ZEPLOD_LIB_TARGET` instead of a hard-coded `app`. The default remains `app`. `CONFIG_*` symbols used by conditional compilation are exported as CMake variables by the config-generation step. Each platform has `ports/<rtos>/CMakeLists.txt`, which brings in the kernel sources, builds the Zeplod library, and links a test or an application.

### 4.11 Platform-service seams

S6 provides these on demand. S3 wave 2e only defines the hooks and keeps the Zephyr implementation.

**Table 12. Platform-service hooks**

| Service | Hook | Zephyr implementation |
| --- | --- | --- |
| Console output | `zepl_platform_console_vprintf(fmt, ap)` | printk or RTT. A vprintf-style hook carries formatted output from `sys_log.c`, `sys_memory.c`, and `app_main.c` |
| Key-value store | init, save, and load | settings subsystem |
| Reboot | `zepl_platform_reboot(zepl_reboot_type_t type)` | `sys_reboot`, distinguishing `ZEPL_REBOOT_WARM` and `ZEPL_REBOOT_COLD` |
| Image confirm | `zepl_platform_boot_confirm()` | `boot_write_img_confirmed`, called from `ota_module.c` |
| Request upgrade | `zepl_platform_boot_request_upgrade(test_only)` | `boot_request_upgrade`, called from `ota_module.c` |
| Hardware watchdog | install and feed | wdt driver |
| Fault hook | call site of `zepl_fault_dump_record()` | called from the HardFault handler |
| shell | command-registration macros and a print API | Zephyr shell. Other platforms use a minimal console |

### 4.12 Compared alternatives

Four candidates for the abstract API are in table 13.

**Table 13. Abstract API candidates**

| Option | Decision | Reason |
| --- | --- | --- |
| A. Own `zepl_os_*`, one native port per RTOS | Recommended | The surface is cut to real use. Zephyr can be zero-cost passthrough. No dependence on how complete a third-party layer is |
| B. CMSIS-RTOS2 as the public API | Rejected | No slab, atomics, spinlock, or delayable work. Zephyr's CMSIS layer is a subset and the official docs list unsupported items. RTX5 and NuttX join has no timeout |
| C. Own API, but only one CMSIS-RTOS2 port | Rejected | The official ThreadX compatibility layer covers FreeRTOS, OSEK, and POSIX. No official NuttX adapter was found |
| D. Pure macro aliases, no function layer | Rejected | Cannot express a join wrapper, queue wait, or other semantic differences, and cannot state a uniform context rule |

Option C can be reused later as a low-cost RTX5 implementation under S5b, and will be judged then.

Other choices, with the recommended side first:

- **Zephyr port shape:** aliases plus inline passthrough. A wrapper struct on every port would change public structure layout on Zephyr and break G2.
- **Non-Zephyr configuration:** Kconfig plus kconfiglib. A hand-written `zepl_config.h` would be a second set of defaults for 206 symbols.
- **Tests:** a ztest-compatible runner, and tests call OSAL names. Rewriting the tests in Unity would rewrite 41 files and leave the Zephyr twister flow.
- **Stack macros:** keep both families. Unifying them would change the layout of `ipc_service_t` on Zephyr (D12).
- **Whitelist grain:** per file, and split mixed files. Section-level registration cannot be checked automatically (D13).

## 5. Risks and boundary checks

**Table 14. Risks and mitigation**

| ID | Risk | Impact | Mitigation |
| --- | --- | --- | --- |
| R1 | Migration changes behavior | Zephyr regression | Zephyr port is passthrough. Mechanical replacement by primitive family. Each wave runs the CI `native_sim` matrix. Compare the `--size` baseline |
| R2 | Renaming types in public headers breaks a published contract | Applications fail to compile | On Zephyr every type is an alias. Layout and source compatibility stay. Do not bump `@version` |
| R3 | A join wrapper is not equivalent on an RTOS with no join | Lifetime contract fails | Check A2 in S2 first. S4 reruns the event and IPC lifetime suites on the second RTOS |
| R4 | After join returns, the joined thread still briefly uses its stack or control block | Recreate corrupts the stack | Check A8 in S2 by recreating immediately after join, 1000 times. If it fails, stop and revise |
| R5 | Timer callback context differs, single-core busy-wait or pure yield starves, and simulated-ISR tests break | Hidden deadlock, livelock, the locking path taken by mistake, or a test that passes or fails for the wrong reason | The contract is non-blocking (no lock, no block) and `_from_isr` is T/I-safe. `event_publish_from_isr` calls `event_queue_enqueue_isr` directly. `event_timer.c:457-460,657-660` and `event_queue.c:97-99` use `zepl_os_thread_sleep(ZEPL_OS_MS(1))` when `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` (about a 100 ms ceiling). Of the four simulated-ISR tests, `test_event_priority.c:87` calls `event_queue_enqueue_isr`, `:643,703` switch to periodic mode, and `test_data_bus.c:193,992` call internal `data_bus_publish_isr_internal` when `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` |
| R17 | `memset` while a lock is held, or a second `init` without `deinit` | FreeRTOS TCB `uxMutexesHeld` breaks. RT-Thread kernel-object lists break | Drop the zero-init lock probe. Move the single locks `g_sys_log.lock` and `g_wdt.lock` out of the `memset` range, use static `ZEPL_OS_MUTEX_DEFINE`, and unlock properly. `sys_memory.c` keeps `pools[i].lock` and `tracker.lock` in contiguous order so same-rank `lock_order` addresses stay monotonic. Add static `ZEPL_OS_MUTEX_DEFINE(g_sys_mem_init_lock)` to serialize `sys_mem_init`. After a repeat-init quiesce check, unlock, `zepl_os_mutex_deinit()` the initialized locks, then `memset`. S3 waves 2b and 2d add `zepl_os_*_deinit()` or one-time init at the 7-plus module and service sites |
| R6 | A bad priority map changes relative thread order | Real-time behavior changes | Map in the port and static-assert it. A conformance test checks relative order |
| R7 | A FreeRTOS critical section masks only some interrupts | Data shared with a higher-priority ISR is unprotected | The porting guide states the mask range. The data-bus ISR-shared lock is a review focus for every port |
| R8 | Tick resolution differs, or a non-zero timeout rounds to 0 | Timeout tests fail. Seven 1 ms sleeps become busy-waits | The rounding rule is in the section 4.4 common rules. Check A5 in S2 |
| R9 | Two configuration tracks produce two sets of defaults | Documents and code drift | Kconfig is the single source on every platform (D2) |
| R10 | Many ports raise the maintenance cost | Long-term cost | The OSAL surface stops at section 2.2. The boundary script stops the dependency from growing back. A port that no product uses is not required work |
| R11 | S3 touches about 130 files and the scope runs away | The work stops halfway | The boundary script may only shrink counts. Each wave is separately acceptable and separately committed, so it can be reverted |
| R12 | The API shape turns out wrong only after migration | A wide rewrite | The second RTOS OSAL slice moves forward to S2. If A2, A4, A5, A7, or A8 fails, do not enter S3 |
| R13 | Existing issues get fixed in passing | Regressions are hard to attribute | The pseudo `CONFIG` macros and three other items are only recorded. The migration script is committed separately from other edits |
| R14 | The `qemu_riscv32` gate is not in CI | Windows-path regressions show up late | It is a stage gate, run locally, with evidence kept (D14) |
| R15 | Boundary rules miss a Zephyr symbol | The neutral set looks done while a dependency remains for other RTOSes | Rules cover every `k_` prefix. `--audit` requires every distinct hit to have a mapping. An unmapped symbol is an error. The initial map comes from the controller's prototype |
| R16 | Test sources include `<zephyr/ztest.h>` directly | The `tests/` goal cannot be reached | Wave 2f wraps them with `zepl_test.h`. See section 4.9 |

Resource budget: the Zephyr path adds no RAM, ROM, or call overhead. Extra cost on other ports comes from the join wrapper (one semaphore per thread), the built-in binary semaphore in `wait_data`, and the shared slab. Those numbers are measured in S2 and written into the porting guide. They are not estimated here.

Rollback: S0 through S2 only add files, except a few registration lines in the root `CMakeLists` and Kconfig from OSAL-011, which revert directly. Each S3 wave is one commit and can be reverted alone. Access after S4 is directory-isolated. Deleting the directory removes it.

## 6. Stage plan

FreeRTOS OSAL slice (S2) comes before framework migration (S3): check the API shape on the port with the largest capability gap before touching about 130 files. After the framework runs on FreeRTOS (S4), S5a adapts RT-Thread and re-checks G3. ThreadX, CMSIS-RTX5, and NuttX are S5b and deferred.

```text
S0 guardrails  -> S1 OSAL + Zephyr port -> S2 FreeRTOS slice -> S3 migration -> S4 full FreeRTOS -> S5a full RT-Thread (G3 re-check)
 baseline         add only, no framework   check the abstraction   Zephyr zero regression   check G3, G4    required in this roadmap
                                                                                            S5b (ThreadX and others deferred) and S6 are on demand
```

### S0 Guardrails and baseline

Turn "how much coupling, and where" into numbers a script can check, and put the frozen baseline under version control, before framework code changes.

| ID | Work | Deliverable |
| --- | --- | --- |
| OSAL-001 | Boundary script | `scripts/check_osal_boundary.py` and a baseline file. `--ratchet` may only shrink counts. `--goal` requires the neutral set to be zero. `--audit` requires every distinct hit to have a mapping (OSAL name, hook, or exception) or it fails. Rules and exemptions are below |
| OSAL-002 | Size baseline | `scripts/size_baseline.py` records each `--size` field and the function count after a build. The snapshot covers `native_sim`, `qemu_riscv32`, and `nucleo_f767zi`. The G2 comparison uses the `nucleo_f767zi` default application. Chip SRAM totals 512 KB (128 KB DTCM plus the 384 KB default sram0 link region). The default application configuration builds |
| OSAL-003 | Publish the frozen baseline | Publish this design as the paired Chinese and English architecture documents numbered 28. Register the document index, the code-to-doc map, and `BILINGUAL_MAPPING` |

The boundary script uses nine rule classes. `--ratchet` counts raw text, including hits in comments. `--goal` strips comments and string literals first, otherwise a comment such as `CONFIG_APPLICATION_INIT` makes the goal unreachable. The baseline is recorded per file and per class. A false hit only inflates the count. It does not hide a real hit.

- Zephyr headers: a line containing `#include <zephyr/`.
- Kernel symbols: any identifier starting with `k_`, plus `irq_lock` and `irq_unlock`. This repository has no Zeplod identifier with a `k_` prefix, so the rule covers every `k_*` function, type, and macro, including rare names such as `k_cycle_get_64`.
- Zephyr time and byte-order functions: prefixes `sys_timepoint_`, `sys_clock_`, `sys_get_le`, and `sys_put_le`. Eight names.
- Zephyr types: `atomic_t`, `atomic_val_t`, and `struct device`.
- Zephyr macros: uppercase identifiers starting with `K_`, plus `SYS_INIT`, `IS_ENABLED(`, `BUILD_ASSERT`, `__ASSERT`, `__ASSERT_NO_MSG`, `ARG_UNUSED`, `CONTAINER_OF`, `ARRAY_SIZE`, `__aligned`, `__noinit`, `ATOMIC_INIT`, `MIN(`, `MAX(`, `BIT(`, `SYS_REBOOT_*`, `BOOT_UPGRADE_*`, `WDT_FLAG_RESET_SOC`, and `WDT_OPT_NONE`.
- Logging: identifiers starting with `LOG_`, including `LOG_MODULE_REGISTER`, `LOG_MODULE_DECLARE`, and `LOG_LEVEL_*`.
- Atomic calls: function calls starting with `atomic_`.
- Subsystems: prefixes `shell_`, `SHELL_`, `DT_`, `DEVICE_DT_`, `settings_`, `boot_`, `mgmt_`, `img_mgmt_`, `net_`, `wifi_`, `pm_device_`, `flash_`, and `SEGGER_RTT_`, or the names `sys_reboot`, `printk(`, `wdt_install_timeout`, `wdt_setup`, `wdt_feed`, and `device_is_ready`. The prefixes `uart_`, `gpio_`, and `wdt_` overlap Zeplod names (`uart_rx_thread`, `gpio_passed`, `wdt_lock`) and are not prefix-matched. UART and GPIO drivers appear only in two whitelisted examples. The watchdog is matched by the explicit function names above. Further overlaps are registered as Zeplod-owned exceptions in the script config. One known case is the test identifier `boot_name` (`tests/test_state_machine.c`).
- Zephyr configuration: a `CONFIG_` symbol that is neither in the Zeplod-owned list nor in the exemption list. The owned list is exported from Kconfig files in the repository. A platform parameter that a port Kconfig fragment provides under the same name counts as owned. The exemption list lives in the script config and initially contains only the six pseudo `CONFIG` macros from section 2.6 (D15).

The mapping audit exists because three review rounds kept finding Zephyr symbols that a prefix list had missed. The controller ran this rule set read-only on main@c033b72 (without the audit). The script is `2026-12-06-osal-boundary-prototype.py` beside the draft. It only reads, and it runs from the repository root. After v3.5 added `__ASSERT_NO_MSG`, `SYS_REBOOT_*`, `BOOT_UPGRADE_*`, `WDT_FLAG_RESET_SOC`, `WDT_OPT_NONE`, and `device_is_ready`, the measured distinct-symbol counts in the neutral set (164 C/H files), with comments and strings removed, are: headers 21, kernel 65, time and byte order 8, types 3, macros 37, logging 7, atomics 9, subsystems 23, and Zephyr `CONFIG` symbols 9. Those lists are the initial map.

Done when the script writes the baseline, document gates and the other existing gates still pass, and no C/H file changed.

### S1 OSAL kernel layer and Zephyr port

Stand up the interface and the conformance tests. Framework code does not change yet.

| ID | Work | Deliverable |
| --- | --- | --- |
| OSAL-010 | Public headers | Every header in section 4.4, with Chinese Doxygen, including `zepl_os_thread_id_t`, `deinit`, `ZEPL_OS_TIMER_RUNS_IN_ISR`, and the standard errno fallbacks |
| OSAL-011 | Zephyr port and build hookup | `src/osal/`, `ZEPL_OS_PORT` selection (default `zephyr`), and registration in the root CMake and Kconfig |
| OSAL-012 | Conformance tests | `tests/osal/`, at least one contract test per primitive, passing on Zephyr. Also add `tests/compat/zepl_test.h` so new tests do not include a Zephyr header directly |
| OSAL-013 | First porting guide | The 64-plus-5 interface list and the 11-step draft are in "Porting guide draft" below. FreeRTOS and RT-Thread cover configuration and differences. ThreadX is marked deferred only |

Done when `native_sim`, `qemu_riscv32`, and the ARM cross-build all pass, conformance tests pass, Doxygen adds no warnings, and the boundary baseline is unchanged.

### S2 FreeRTOS OSAL slice

Before framework code moves, use the FreeRTOS port, which lacks the most native features, to test whether the section 4.4 shape holds (D1).

| ID | Work | Deliverable |
| --- | --- | --- |
| OSAL-020 | FreeRTOS port types and kernel functions | `src/osal/port/freertos/` and the port type header. Implement the 64 functions (tables 5 through 10). Missing native features (join wrapper, slab, init table, ISR check, and bit-atomic fallback) use `src/osal/common/` |
| OSAL-021 | Conformance tests pass on FreeRTOS | Reuse `tests/osal/`. Add tests for recreate immediately after join, create suspended then set the name then start, `wait_data`, 1 ms sleep, relative priority order, `_from_isr` called safely from a timer-thread callback, and all five `deinit` functions as safe no-ops on an all-zero object and as reusable after `deinit`. These check A2, A4, A5, A7, and A8. Also compile the `src/osal/common/` binary-notify message queue, shared slab, and join wrapper on Zephyr as a reference, and run the same conformance tests. The reference is compiled only in the test build, not in the product build. It uses its own type header (message queue with a built-in binary notify semaphore, thread control block with an exit semaphore), switched in only by the test include path |
| OSAL-022 | Minimal build entry | `ports/freertos/` compiles only OSAL and the conformance tests (POSIX or MSVC-MinGW host simulation). Configuration is a hand-written minimal config header that checks `configSUPPORT_STATIC_ALLOCATION=1`, `configUSE_MUTEXES=1`, `configUSE_TIMERS=1`, `configTIMER_TASK_PRIORITY`, and related switches. No framework and no Kconfig |

Done when every conformance test passes on FreeRTOS and A2, A4, A5, A7, and A8 each have a measured record. If any assumption fails, stop and revise this document. Do not enter S3.

### S3 Framework migration

Clear the neutral set while Zephyr behavior stays the same. Six waves. Each wave is a global mechanical replacement for one primitive family, driven by a migration script and an explicit map. The exact file list for each wave is exported from the boundary baseline and written into that wave's work package after freeze.

| Wave | Scope | Main replacement and explicit fixes |
| --- | --- | --- |
| 2a | Base macros | `IS_ENABLED`, `ARG_UNUSED`, `ARRAY_SIZE`, `CONTAINER_OF`, `MIN`, `MAX`, `BIT`, `__aligned` (`event_system.c:33` and `sys_timer.c:132` become `ZEPL_OS_ALIGNED(_Alignof(...))`), `__noinit` (remove `<zephyr/linker/sections.h>` at `sys_fault_dump.c:19`), `ATOMIC_INIT`, `BUILD_ASSERT`, `__ASSERT`, `__ASSERT_NO_MSG`, `LOG_*` and `LOG_MODULE_*`, `SYS_INIT`, byte-order functions, and Zephyr `CONFIG_*` |
| 2b | Synchronization and atomics | mutex, sem, spinlock, `irq_lock`, `atomic_*`. Move the single locks `sys_log.lock` and `g_wdt.lock` out of `memset` structs, use static `ZEPL_OS_MUTEX_DEFINE`, and unlock properly. `sys_memory.c` keeps `pools[i].lock` and `tracker.lock` contiguous so same-rank lock addresses stay monotonic, adds static `ZEPL_OS_MUTEX_DEFINE(g_sys_mem_init_lock)` to serialize `sys_mem_init`, and after `mem_reinit_try_quiesce` unlocks, calls `zepl_os_mutex_deinit()` on initialized locks, then `memset`. Add `deinit` or one-time init across the tree: `ipc_service_lifecycle.c:93-125`, `ipc_pending_table.c:57` (init at init time, only `sem_reset` on allocate), `event_dispatcher.c:359,421,609-641`, `event_system_lifecycle.c:166,174,426-494`, `event_queue.c:540,1061-1105`, `data_bus.c:158,162,190-280`, `module_manager_lifecycle.c:31-32,223-293`, `sys_timer.c:204-205,227,254,346-347`, `sys_watchdog.c:111,233,253`. `data_bus_ready_signal` (`data_bus_ready.c:129`) uses T/I-safe `zepl_os_sem_give_from_isr` |
| 2c | Time and memory | uptime, sleep, timepoint, cycle, busy_wait, slab, heap (`zepl_os_slab_free(s, block)`) |
| 2d | Threads, queues, timers | thread (distinguish `zepl_os_thread_t` and `zepl_os_thread_id_t`, including `zepl_os_thread_deinit` and the `lock_order.c` / `event_sticky.c` switch), msgq (including `k_poll`, `purge`, `deinit`), timer (including `deinit`), delayable work. `event_queue.h` exports `event_queue_enqueue_isr` so `event_publish_common(..., from_isr=true)` calls it directly. `event_timer.c:457-460,657-660` and `event_queue.c:97-99` use `zepl_os_thread_sleep(ZEPL_OS_MS(1))` when `ZEPL_OS_TIMER_RUNS_IN_ISR == 0` (about a 100 ms ceiling). `sys_watchdog.c:309` fixes the crossed stack macro to `ZEPL_OS_KSTACK_SIZEOF`. `sys_timer.c:132` `g_expire_q_buf`, `event_system.c:33`, and `ipc_service.h:202-206` use `ZEPL_OS_MSGQ_STORAGE_SIZE`. `sys_timer.c:774` uses `zepl_os_msgq_put_from_isr`. `event_queue_init` passes `storage_size` as `ZEPL_OS_MSGQ_STORAGE_SIZE(sizeof(event_t), capacity)`. `sys_timer.c:204-205,227,254,346-347` calls `deinit` before reset (slot reuse only `sem_reset`) |
| 2e | Public headers and configuration | Remove Zephyr headers from `include/zeplod/**` (including three `k_tid_t` at `sys_watchdog.h:154,161,168` and three `struct k_thread*` at `ipc_service.h:135,162,178`, replaced by `zepl_os_thread_id_t`). `app_config.h` goes through `zepl_os_cfg.h`. Split the six mixed files (`WDT_OPT_NONE` at `sys_watchdog.c:39-41` moves with the hardware path into `sys_watchdog_zephyr.c`). Register the whitelist per file. Remove the unused `<zephyr/logging/log_ctrl.h>` at `sys_log.c:19` |
| 2f | Test migration | `tests/` uses OSAL names and `zepl_test.h`. Rewrite `tests/ztest_sync.h` on OSAL. Four simulated-ISR tests: `test_event_priority.c:87` calls `event_queue_enqueue_isr`, `:643,703` use periodic mode, `test_data_bus.c:193,992` keeps `data_bus_publish` when `ZEPL_OS_TIMER_RUNS_IN_ISR == 1` and calls internal `data_bus_publish_isr_internal` from `data_bus_channel.h` when it is 0. `test_event_sticky.c:446` uses `event_publish_from_isr` |

Each wave is done when the CI (or the local equivalent) `native_sim` matrix is green, asan/ubsan, twister, and the ARM cross-build are green, document gates and `git diff --check` pass, that wave's boundary classes are zero, and `--size` plus function count of the default app on `nucleo_f767zi` stay inside the G2 threshold.

S3 as a whole is done when `python scripts/check_osal_boundary.py --goal` exits 0, Doxygen adds no warnings, and the full `qemu_riscv32` matrix has been run once on local Windows with evidence kept (D14).

Closing S3 updates two `AGENTS.md` rules: the include order in section 5, and section 8's "register with `SYS_INIT`" becomes `ZEPL_INIT_DEFINE`. That is a controlled change of the source of truth and needs Owner approval before it is done.

### S4 Framework on FreeRTOS

Use the same framework tests to show that adding an RTOS does not change framework code (G3), and build the three shared facilities: configuration, build, and the test runner.

| ID | Work | Deliverable |
| --- | --- | --- |
| OSAL-030 | Config-generation prototype | Check A3: kconfiglib parses Zeplod Kconfig and emits `zepl_autoconf.h`. Kconfig references to Zephyr symbols become port conditions or port capability symbols |
| OSAL-031 | Library build | Parameterize the target name in module `CMakeLists`. Extend `ports/freertos/CMakeLists.txt` to compile the full framework |
| OSAL-032 | Test compatibility | Non-Zephyr implementation of `zepl_test.h` under `tests/compat/` |
| OSAL-033 | Verification and CI preparation | Run conformance tests and the framework suite on FreeRTOS host simulation (POSIX or MSVC-MinGW). After the local run is green, changing `.github/workflows/ci.yml` still needs a separate Owner approval (D8) |
| OSAL-034 | Porting guide | Turn the checklist below into an operable chapter. Attach the FreeRTOS known-difference table (timer-task context, critical-section mask depth, bit-atomic implementation) and the extra cost measured in S2 |

Done when conformance tests and the framework suite pass on FreeRTOS, each framework test is reconciled with the Zephyr result and every difference is explained, and G3 holds.

### S5 More RTOSes (S5a required, S5b deferred)

- **S5a: full framework on RT-Thread (in this roadmap).** Scope is `src/osal/port/rtthread/`, `ports/rtthread/` (conformance tests, full framework build, and a porting-guide difference table covering `rt_*_detach`, binary-notify `wait_data`, the `rt_mq` per-message header size, hard versus soft timer choice, and the `RT_USING_TIMER_SOFT` configuration), plus a G3 re-check that framework sources are unchanged from the end of S3.
- **S5b: the other RTOSes (deferred, not scheduled).** **ThreadX is deferred by an explicit Owner decision and is not implemented.** CMSIS-RTX5 and NuttX are likewise on demand and not scheduled. Table 15 keeps their technical baseline.

**Table 15. Porting notes per RTOS**

| RTOS | Roadmap | Relative difficulty | Needs shared fallback | Native facilities and key config | Host check |
| --- | --- | --- | --- | --- | --- |
| FreeRTOS | Required now (S2+S4) | High | join, slab, delayable work, ISR check, init table, bit-level atomic CAS loop | `xQueuePeek`, `xQueueReset`, `atomic.h`. Requires `configSUPPORT_STATIC_ALLOCATION=1`, `configUSE_MUTEXES=1`, `configUSE_TIMERS=1`. `configTIMER_TASK_PRIORITY` should be above business threads (short-sleep backoff when `ZEPL_OS_TIMER_RUNS_IN_ISR==0`) | POSIX and MSVC-MinGW ports |
| RT-Thread | Required now (S5a) | Low | join, binary-notify `wait_data`, init table (or `INIT_xxx_EXPORT`) | Kconfig, `rt_mp`, `rtatomic.h`, `rt_workqueue`, finsh, ulog. Configure `rt_*_detach` and `RT_USING_TIMER_SOFT` | simulator and QEMU BSP, utest |
| NuttX | Deferred (S5b) | Medium | join timeout, queue purge, binary-notify `wait_data`, init table | Kconfig, `atomic_*`, mempool, `work_queue`, NSH | `sim` board |
| CMSIS-RTX5 | Deferred (S5b) | Medium-high | join timeout, atomics, ISR check, interrupt lock, delayable work, init table | static object attribute block, `osMemoryPool` | unverified |
| ThreadX | **Deferred, not scheduled** | High | join, binary-notify `wait_data`, delayable work, atomics, ISR check, init table. Queues also need a private implementation when a message exceeds 64 bytes | static create, `tx_block_pool`, `tx_queue_flush` | Linux port |

### S6 Platform services

On demand. For an RTOS that is already connected (FreeRTOS or RT-Thread), fill in the section 4.11 platform services, plus a network backend and OTA transport, when a product needs them.

### Porting checklist

Adapting a new RTOS is 11 steps. The skeleton is below. The OSAL-013 porting-guide draft follows it.

1. Pin the kernel version and origin, and confirm the license.
2. Provide the port type header: object types (including `zepl_os_thread_id_t`), stack type, timeout type, storage-size macros (including the RT-Thread message-header overhead), and the standard errno fallback.
3. Implement the 64 kernel functions (tables 5 through 10, including `deinit` and `thread_get_id`). Use `src/osal/common/` where the native feature is missing.
4. Map priorities, and check kernel configuration: static allocation, priority inheritance, tick rate, heap and stack sizes, timer context, and timer-task priority.
5. Provide the port Kconfig fragment, declaring `ZEPL_OS_HAS_*` and `ZEPL_OS_TIMER_RUNS_IN_ISR`.
6. Provide the init table and `zepl_start()`, and connect them to the kernel boot entry.
7. Connect config generation and provide the kernel's own config-header template.
8. Provide a log output hook that can be called from an ISR.
9. Provide the build entry and the toolchain file.
10. Pass conformance tests, then the framework suite.
11. Add board services as needed (console, key-value store, watchdog, fault hook, reboot), write that RTOS's known-difference table, and connect CI as needed.

### Porting guide draft

This is the OSAL-013 draft. It turns the 11 steps above into instructions that can be carried out. The RTOSes to implement are FreeRTOS (S2 and S4) and RT-Thread (S5a). ThreadX stays deferred and is not scheduled: each step only notes the difference. There is no implementation procedure and no `ports/threadx/` directory.

Versions and licenses follow table 4 in section 3.1: FreeRTOS-Kernel V11.3.3 (MIT) and RT-Thread v5.3.0 (Apache-2.0). Use only those official tags. ThreadX 6.5.2 (MIT) is a note only.

#### Interface list

The table below lists every function in tables 5 through 11 of section 4.4. The first 64 are kernel functions. The last 5 are optional delayable work and are not part of the 64. Macros for stacks, static objects, configuration, logging, asserts, and utilities stay in tables 5 through 10 and are not counted again.

| No. | Function | Header | Context | Group |
| --- | --- | --- | --- | --- |
| 1 | `zepl_os_thread_create` | `zepl_os_thread.h` | T | kernel |
| 2 | `zepl_os_thread_start` | `zepl_os_thread.h` | T | kernel |
| 3 | `zepl_os_thread_join` | `zepl_os_thread.h` | T | kernel |
| 4 | `zepl_os_thread_deinit` | `zepl_os_thread.h` | T | kernel |
| 5 | `zepl_os_thread_get_id` | `zepl_os_thread.h` | T | kernel |
| 6 | `zepl_os_thread_self` | `zepl_os_thread.h` | T | kernel |
| 7 | `zepl_os_thread_set_name` | `zepl_os_thread.h` | T | kernel |
| 8 | `zepl_os_thread_yield` | `zepl_os_thread.h` | T | kernel |
| 9 | `zepl_os_thread_sleep` | `zepl_os_thread.h` | T | kernel |
| 10 | `zepl_os_mutex_init` | `zepl_os_sync.h` | T | kernel |
| 11 | `zepl_os_mutex_deinit` | `zepl_os_sync.h` | T | kernel |
| 12 | `zepl_os_mutex_lock` | `zepl_os_sync.h` | T | kernel |
| 13 | `zepl_os_mutex_unlock` | `zepl_os_sync.h` | T | kernel |
| 14 | `zepl_os_sem_init` | `zepl_os_sync.h` | T | kernel |
| 15 | `zepl_os_sem_deinit` | `zepl_os_sync.h` | T | kernel |
| 16 | `zepl_os_sem_give` | `zepl_os_sync.h` | T | kernel |
| 17 | `zepl_os_sem_give_from_isr` | `zepl_os_sync.h` | T/I | kernel |
| 18 | `zepl_os_sem_take` | `zepl_os_sync.h` | T | kernel |
| 19 | `zepl_os_sem_reset` | `zepl_os_sync.h` | T | kernel |
| 20 | `zepl_os_spin_lock` | `zepl_os_sync.h` | T/I | kernel |
| 21 | `zepl_os_spin_unlock` | `zepl_os_sync.h` | T/I | kernel |
| 22 | `zepl_os_irq_lock` | `zepl_os_sync.h` | T/I | kernel |
| 23 | `zepl_os_irq_unlock` | `zepl_os_sync.h` | T/I | kernel |
| 24 | `zepl_os_msgq_init` | `zepl_os_msgq.h` | T | kernel |
| 25 | `zepl_os_msgq_deinit` | `zepl_os_msgq.h` | T | kernel |
| 26 | `zepl_os_msgq_put` | `zepl_os_msgq.h` | T | kernel |
| 27 | `zepl_os_msgq_put_from_isr` | `zepl_os_msgq.h` | T/I | kernel |
| 28 | `zepl_os_msgq_get` | `zepl_os_msgq.h` | T | kernel |
| 29 | `zepl_os_msgq_purge` | `zepl_os_msgq.h` | T | kernel |
| 30 | `zepl_os_msgq_num_used_get` | `zepl_os_msgq.h` | T/I | kernel |
| 31 | `zepl_os_msgq_get_attrs` | `zepl_os_msgq.h` | T/I | kernel |
| 32 | `zepl_os_msgq_wait_data` | `zepl_os_msgq.h` | T | kernel |
| 33 | `zepl_os_slab_alloc` | `zepl_os_mem.h` | T/I | kernel |
| 34 | `zepl_os_slab_free` | `zepl_os_mem.h` | T/I | kernel |
| 35 | `zepl_os_slab_num_used_get` | `zepl_os_mem.h` | T | kernel |
| 36 | `zepl_os_slab_num_free_get` | `zepl_os_mem.h` | T | kernel |
| 37 | `zepl_os_heap_alloc` | `zepl_os_mem.h` | T | kernel |
| 38 | `zepl_os_heap_free` | `zepl_os_mem.h` | T | kernel |
| 39 | `zepl_os_timer_init` | `zepl_os_timer.h` | T | kernel |
| 40 | `zepl_os_timer_deinit` | `zepl_os_timer.h` | T | kernel |
| 41 | `zepl_os_timer_start` | `zepl_os_timer.h` | T | kernel |
| 42 | `zepl_os_timer_stop` | `zepl_os_timer.h` | T | kernel |
| 43 | `zepl_os_uptime_get` | `zepl_os_time.h` | T/I | kernel |
| 44 | `zepl_os_uptime_get_32` | `zepl_os_time.h` | T/I | kernel |
| 45 | `zepl_os_deadline_calc` | `zepl_os_time.h` | T | kernel |
| 46 | `zepl_os_deadline_timeout` | `zepl_os_time.h` | T | kernel |
| 47 | `zepl_os_deadline_expired` | `zepl_os_time.h` | T | kernel |
| 48 | `zepl_os_cycle_get_64` | `zepl_os_time.h` | optional | kernel, gated by `ZEPL_OS_HAS_CYCLE64` |
| 49 | `zepl_os_hw_cycles_per_sec` | `zepl_os_time.h` | optional | kernel, gated by `ZEPL_OS_HAS_CYCLE64` |
| 50 | `zepl_os_busy_wait` | `zepl_os_time.h` | optional | kernel, gated by `ZEPL_OS_HAS_BUSY_WAIT` |
| 51 | `zepl_os_atomic_get` | `zepl_os_atomic.h` | T/I | kernel |
| 52 | `zepl_os_atomic_set` | `zepl_os_atomic.h` | T/I | kernel |
| 53 | `zepl_os_atomic_inc` | `zepl_os_atomic.h` | T/I | kernel |
| 54 | `zepl_os_atomic_dec` | `zepl_os_atomic.h` | T/I | kernel |
| 55 | `zepl_os_atomic_add` | `zepl_os_atomic.h` | T/I | kernel |
| 56 | `zepl_os_atomic_clear` | `zepl_os_atomic.h` | T/I | kernel |
| 57 | `zepl_os_atomic_cas` | `zepl_os_atomic.h` | T/I | kernel |
| 58 | `zepl_os_atomic_test_and_set_bit` | `zepl_os_atomic.h` | T/I | kernel |
| 59 | `zepl_os_atomic_clear_bit` | `zepl_os_atomic.h` | T/I | kernel |
| 60 | `zepl_os_is_in_isr` | `zepl_os_isr.h` | T/I | kernel |
| 61 | `zepl_os_get_le16` | `zepl_os_util.h` | - | kernel |
| 62 | `zepl_os_get_le32` | `zepl_os_util.h` | - | kernel |
| 63 | `zepl_os_put_le16` | `zepl_os_util.h` | - | kernel |
| 64 | `zepl_os_put_le32` | `zepl_os_util.h` | - | kernel |
| 65 | `zepl_os_workq_start` | `zepl_os_dwork.h` | T | optional, not in the 64 |
| 66 | `zepl_os_dwork_init` | `zepl_os_dwork.h` | T | optional, not in the 64 |
| 67 | `zepl_os_dwork_schedule` | `zepl_os_dwork.h` | T | optional, not in the 64 |
| 68 | `zepl_os_dwork_reschedule` | `zepl_os_dwork.h` | T | optional, not in the 64 |
| 69 | `zepl_os_dwork_cancel_sync` | `zepl_os_dwork.h` | T | optional, not in the 64 |

#### The 11 steps

1. Pin the kernel version, origin, and license. FreeRTOS uses FreeRTOS-Kernel V11.3.3. RT-Thread uses v5.3.0. The source is the official tag named in section 3.3. The licenses are MIT and Apache-2.0. Keep the kernel's own SPDX in the port tree. Do not put a Zephyr license header on third-party kernel sources. ThreadX is deferred: do not fetch it and do not add it to the build.
2. Provide the port type header. Object types, the stack type, the timeout type, `zepl_os_thread_id_t` (FreeRTOS `TaskHandle_t`, RT-Thread `rt_thread_t`), and the storage-size macros live there. `ZEPL_OS_MSGQ_STORAGE_SIZE` must be an integer constant expression and sizes only the buffer. On RT-Thread it includes the per-message `struct rt_mq_message` pointer header and alignment padding. Include `<errno.h>` first, then provide `#ifndef` numeric fallbacks for missing negative errnos. The FreeRTOS port maps queue and mutex status onto that set. The RT-Thread port maps `rt_err_t` onto the same set. All five `deinit` functions return 0 for an all-zero control block. ThreadX is deferred. Its per-message limit is 64 bytes, so a longer message cannot use the native queue directly.
3. Implement the 64 kernel functions above. Missing native features go in `src/osal/common/`, not in framework sources. FreeRTOS needs a shared fallback for timed join, slab, the init table, the ISR check, bit atomics (a compare-and-swap loop when `atomic.h` has only a word operation), and delayable work. `wait_data` uses `xQueuePeek`. `purge` uses `xQueueReset`. A `_from_isr` function selects the `FromISR` API or the ordinary API with a zero timeout according to `zepl_os_is_in_isr()`. RT-Thread needs a shared fallback for timed join, binary-notify `wait_data` (no peek), and the init table (or `INIT_xxx_EXPORT`). `deinit` calls the matching `rt_*_detach`. The slab uses `rt_mp`. Atomics use `rtatomic.h`. The Zephyr port stays an inline passthrough and does not use these fallbacks. ThreadX is deferred. It also lacks join, atomics, an ISR check, and delayable work.
4. Map priorities and check kernel configuration. The framework writes only a logical priority. A smaller number is higher. RT-Thread matches Zephyr. The FreeRTOS port inverts the value. FreeRTOS requires `configSUPPORT_STATIC_ALLOCATION=1`, `configUSE_MUTEXES=1`, and `configUSE_TIMERS=1`, and `configTIMER_TASK_PRIORITY` above business threads. A non-zero timeout rounds up to at least one tick. If the critical section masks only some interrupts, the known-difference table states the real mask (R7). RT-Thread uses static `rt_*_init`, a native priority-inheritance mutex, and restorable `rt_hw_interrupt_disable`. `RT_USING_TIMER_SOFT` chooses a hard clock ISR or a soft-timer thread. Heap and stack sizes stay in each kernel's own configuration. ThreadX is deferred. Its mutex is recursive by default, which does not match the non-recursive OSAL mutex.
5. Provide the port Kconfig fragment. Declare `ZEPL_OS_HAS_*` and `ZEPL_OS_TIMER_RUNS_IN_ISR`. FreeRTOS sets the timer macro to 0 because the callback runs on the timer daemon task, not in a hard ISR. RT-Thread follows `RT_USING_TIMER_SOFT`: 0 for the soft timer, 1 for the default clock ISR. `ZEPL_OS_HAS_DWORK` is 1 only when the port or `src/osal/common/` actually provides the five delayable-work functions in the list. FreeRTOS has no native delayable work. Without the shared implementation the macro is 0, and the connectivity module cannot be selected. ThreadX is deferred and gets no Kconfig fragment.
6. Provide the init table and `zepl_start()`. Off Zephyr, `ZEPL_INIT_DEFINE` registers a table executed in ascending `prio`. FreeRTOS has no linker-section init. The port calls the table from the kernel start hook, then enters the application thread. RT-Thread may reuse that table or use `INIT_xxx_EXPORT`, but not both, so one function does not run twice. `zepl_start()` is the framework boot entry. ThreadX is deferred and also has no linker-section init.
7. Connect configuration generation. Off Zephyr, Kconfig plus kconfiglib emits `zepl_autoconf.h`. Framework code keeps the existing `CONFIG_*` names (D2). FreeRTOS also gets a `FreeRTOSConfig.h` template whose static allocation, mutex, timer, and tick settings match step 4. Do not invent a second set of defaults. RT-Thread keeps its own Kconfig and lines it up with the fragments already in `conf/`. ThreadX `tx_user.h` is deferred.
8. Provide the log hook. `zepl_os_log_output()` must be callable from an ISR and must not block. Macros and level arguments keep the shape in section 4.7. FreeRTOS has no built-in logger, so the port supplies the hook. RT-Thread may bridge to ulog only when the chosen backend does not block in an ISR. Otherwise the port supplies its own non-blocking hook. `sys_log` stays a separate channel. ThreadX is deferred.
9. Provide the build entry and the toolchain file. Each RTOS has `ports/<rtos>/CMakeLists.txt`, which brings in the kernel, builds the Zeplod library, and links a test or the application. The Zephyr west path stays as it is. The official FreeRTOS build is CMake. Host checks use the POSIX and MSVC-MinGW ports. The official RT-Thread build is SCons and can emit a CMake project. Host checks use the simulator, a QEMU BSP, and utest. ThreadX has CMake, but this roadmap does not add `ports/threadx/`.
10. Pass conformance tests, then the framework suite. In S2, FreeRTOS reuses `tests/osal/` and adds: recreate immediately after join, create suspended then set the name then start, `wait_data`, a 1 ms sleep, relative priority order, `_from_isr` from a timer-thread callback, and all five all-zero `deinit` functions as safe no-ops that can be reused after `deinit`. Those cases cover A2, A4, A5, A7, and A8. The `src/osal/common/` binary-notify queue, shared slab, and join wrapper are compiled only in the Zephyr test build, not in the product build. If any assumption fails, stop and revise this document. Do not enter the next stage. S5a runs the same suite on RT-Thread and checks `detach`, binary notify, and the message-header size. ThreadX has no test task.
11. Add board services as needed, and write the known-difference table. The services are the section 4.11 console, key-value store, watchdog, fault hook, and reboot. They are filled in at S6 when a product needs them. The FreeRTOS table covers at least the timer-daemon context, the real critical-section mask, the bit-atomic compare-and-swap loop, and the extra RAM measured in S2 (the join semaphore and the `wait_data` object). This draft does not estimate that RAM. The RT-Thread table covers at least `rt_*_detach`, binary-notify `wait_data`, the `rt_mq` per-message header, the hard versus soft timer choice, and `RT_USING_TIMER_SOFT`. Putting the size comparison into `.github/workflows/ci.yml` still needs a separate approval (D8). This guide does not edit CI. The ThreadX differences stay in table 15 and are not scheduled.

## 7. Acceptance

**Table 16. Goals to acceptance**

| Goal | Acceptance | How to judge |
| --- | --- | --- |
| G1 | `python scripts/check_osal_boundary.py --goal` exits 0 | Script output |
| G2 | CI (and the local matrix) tests, sanitizers, twister, and the ARM cross-build all pass. The ARM job builds the `nucleo_f767zi` default app, then `scripts/size_baseline.py` takes each `--size` field and the function-symbol count of the original business and framework objects (exclude new trampolines under `src/osal/`, or list the single `zepl_os_thread_trampoline` separately) and compares them with the S0 baseline. Each size field may change by at most 0.5 percent. The original object-file function count stays the same. Anything beyond that is a regression. Find the cause and get Owner agreement before the next wave | Build and script exit codes, plus the baseline file |
| G3 | After S4 (FreeRTOS) and S5a (RT-Thread), `git diff --stat` shows zero changes in `src/core`, `src/data_bus`, `src/modules`, `src/services`, `src/app`, and `include/zeplod` relative to the end of S3. Allowed changes are each module's `CMakeLists.txt`, Kconfig files, `tests/CMakeLists.txt`, and `tests/compat/` | Diff statistics |
| G4 | Conformance tests and the framework suite on Zephyr, FreeRTOS, and RT-Thread | Test reports |
| G5 | The OSAL interface list matches section 4.4, with no unused interface | Review checklist |

0.5 percent is the default threshold in this document. The Owner confirms it after S0 records the baseline. Function count is the number of function symbols listed by the Zephyr SDK `arm-zephyr-eabi-nm` in the ELF. Adding a size-compare step to `.github/workflows/ci.yml` is inside the D8 approval scope.

## 8. Owner decisions

The following decisions follow Owner direction and the recommended default. They are the basis for implementation and independent re-review.

**Table 17. Decisions**

| ID | Decision | Settled choice | Reason and constraint |
| --- | --- | --- | --- |
| D1 | Target RTOSes and order | FreeRTOS (S2/S4), then RT-Thread (S5a). ThreadX is deferred and not scheduled | Check the abstraction first on the RTOS with the largest gap, then re-check G3 on RT-Thread (no peek, and `detach` semantics). ThreadX is deferred because the Owner said so |
| D2 | Configuration entry off Zephyr | Kconfig plus kconfiglib | Reuse the existing 27 fragments and documents. Avoid two sets of defaults |
| D3 | How public headers become neutral | Type aliases, Zephyr ABI unchanged | Meets G2. Shared code is checked in the S2 FreeRTOS run and the Zephyr reference test |
| D8 | CI changes | Local scripts are implemented now. Editing `.github/workflows/ci.yml` needs another approval | `AGENTS.md` forbids changing CI behavior without an explicit approval |
| D12 | The two Zephyr stack macro families | Keep both | Unifying them would change the layout of `ipc_service_t` on Zephyr and break G2 |
| D13 | Mixed files | Force a split into pure files and register the whitelist per file | Section-level registration cannot be judged automatically |
| D14 | Level of the `qemu_riscv32` gate | A stage gate, with local evidence | Run the local full matrix at the end of S1 and again at the end of S3 |
| D4 | Which wave migrates tests | S3 wave 2f | Prove the migrated tests are equivalent on ztest first |
| D5 | Return type of `event_system_get_queue()` | `zepl_os_msgq_t*` | On Zephyr it is an alias, so source stays compatible |
| D6 | Delayable work | Optional capability, Zephyr passthrough | Only one module uses it. Shared code is added when a need exists |
| D7 | shell | Stay on the whitelist until S6 | shell is not a kernel dependency. Abstracting seven command files pays little |
| D9 | Non-goal confirmation | No native Linux/POSIX port | Same as v2.0 |
| D10 | Names | `zepl_os_*`, `include/zeplod/zepl_os/`, `src/osal/` | As stated |
| D11 | Where the frozen baseline lives | Publish it immediately as this controlled canonical document (OSAL-003) | The draft directory is gitignored and must enter a controlled directory |
| D15 | Six `CONFIG` macros with no Kconfig definition | The boundary script exempts them and records them as existing issues | Defining them would change configuration behavior and is outside N4 |
| D16 | G2 ARM comparison board | `nucleo_f767zi` | The `nucleo_f429zi` default application failed to link. RAM overflowed by 31892 bytes (`kheap__system_heap` 0x10054, SRAM region 0x30000). The Owner switched to `nucleo_f767zi`, which is already in the CI ARM matrix. Chip SRAM totals 512 KB: 128 KB DTCM plus the 384 KB default Zephyr `sram0` link region. Application defaults stay unchanged, and `.github/workflows/ci.yml` is not edited |

## 9. Review record

**Table 18. Pre-review rounds**

| Round | Role | Result | Points |
| --- | --- | --- | --- |
| Round 0 | Controller self-check | — | v3.0 |
| Round 1 | Independent architecture review | Fail, freeze blocked | v3.0 had 2 Critical and 8 Major. 42 code anchors were sampled: 41 held, 1 line number was corrected. Revised to v3.1 |
| Round 2 | Independent architecture review, difference re-review | Fail, freeze blocked | v3.1 closed 2 Critical and 6 Major from round 1. 4 new Major and 2 leftovers. Revised to v3.2. The controller also found one similar hole (tests including `<zephyr/ztest.h>`) |
| Round 3 | Independent architecture review, difference re-review | Conditional pass | All 5 Major and 2 leftovers from round 2 closed. A focused scan added 2 Major (`ota_module.c` calls MCUboot with no hook; `zepl_test.h` location unset) and 7 Minor. Pre-review reached the 3-round cap |
| Condition revision | Controller | Revised to v3.3/v3.4 | Both Major and all 7 Minor handled. A read-only prototype script was added and the counts were corrected |
| External review | External independent model | Fail (3C / 5M / 2m) | C1 timer callback / `_from_isr` / single-core busy-wait / simulated-ISR tests contradict. C2 two BSS-zeroed locks missed, plus `memset` while holding the lock and missing `detach` destroy FreeRTOS and RT-Thread kernel state. C3 `wait_data` counting-semaphore leak livelock and RT-Thread `msgq` header overhead. M1 four signature mismatches. M2 `thread_self` has no meaning for an external thread, and `sys_watchdog.h` `k_tid_t` was missed. M3 six rule misses or source details. M4 missing non-Zephyr `errno` fallback. M5 scope must settle on FreeRTOS plus RT-Thread, with ThreadX deferred. m1/m2 were config details and a log-count correction |
| v3.5 fix | Controller | Revised to v3.5 | All 3C + 5M + 2m landed in the design and the prototype, and went to independent re-review |
| Independent re-review | Independent architecture review | Fail (3C / 3M / 3m) | C-1 `event_timer.c:457` missed, and a single-core pure `yield` starves a lower-priority timer daemon (including `event_queue.c:97`). C-2 simulated-ISR tests in `test_data_bus.c` and `test_event_priority.c` call `data_bus_publish` / `event_queue_enqueue` with no concrete plan. C-3 7-plus module and service repeat `init` / `memset` sites missed, no `zepl_os_thread_deinit()`, and `sys_log` / `sys_wdt` / `sys_mem` probe-lock races. M-1 tables 5 through 10 were 63 functions miscounted as 64. M-2 `sys_timer.c:132,774`, exporting `event_queue_enqueue_isr`, and the `storage_size` join. M-3 `test_event_priority.c:643` calls `k_timer_start` from the callback, and `thread_get_id` had no not-created boundary. m-1/m-2/m-3 were leftover wording, `errno.h` include order, and `__alignof__` / `WDT_OPT_NONE` details |
| v3.6 fix | Controller | Fixed | All 3C + 3M + 3m closed, including adding `zepl_os_thread_deinit()` so tables 5 through 10 total exactly 64 functions |
| Independent difference re-review | Independent architecture review | Conditional pass, then conditions lifted (frozen) | Confirmed 3C/3M/3m closed and the nine prototype counts match. Two narrow release conditions: keep contiguous locks in `sys_memory.c` so same-rank `lock_order` addresses stay monotonic, and state that all five `deinit` functions are safe no-ops on an all-zero object. The controller revised the final text, self-checked it, and marked **frozen baseline v3.6** |

Round numbers in this table are unrelated to risk IDs R1 through R16 in section 5.

## 10. Changes from v2.0

- Evidence was taken again from the current code. v2.0 was written before most of the refactor, and its file-split picture does not match the tree.
- The coupling surface grew from "kernel primitives" to kernel, configuration, logging, atomics, initialization, tests, and build, with a counted baseline.
- The Zephyr port is explicitly type aliases plus inline passthrough.
- Five hard portability rules were added.
- A stand-in for `k_poll`, optional delayable work, a configuration layer, a test layer, and a build layer were added.
- The RTOS set grew from 3 to 6, with a capability comparison and a porting checklist.
- MCU AI and board-abstraction API chapters that do not belong to this design were removed.
- After round 1: the second RTOS OSAL slice moved forward to S2. Assumptions A7 and A8 were added. `wait_data` only waits and does not consume. The whitelist is per file and mixed files are split. Both stack macro families stay. Log macros keep the level argument. Utility macros were counted. The G2 threshold and the G3 allowed-diff range were filled in. The timeout rounding rule was written into the contract.
- After round 2: the neutral set excludes the Zephyr port directories. Boundary rules cover every `k_` prefix, plus time and byte-order functions and `MIN`, `MAX`, and `BIT`. `--goal` ignores comments and uses a `CONFIG` exemption list. The `purge` contract says the notify object stays consistent with the queue. S2 adds a reference test of `src/osal/common/`. G2 collection and where it runs were placed on the CI ARM job. Test sources use `zepl_test.h`. The interface list includes configuration, logging, and utility macros.
- After round 3: two MCUboot hooks and the reboot hook for `recovery_policy.c` were added. `zepl_test.h` is placed in `tests/compat/` and introduced in S1. The boundary script gained an audit mode, and the map is initialized from the read-only prototype. Zephyr `CONFIG_*` symbols in the neutral set were corrected to 9. Pseudo `CONFIG` macros were corrected to 6.
- For external review: section 12 was added. The read-only prototype stays, and three counts were corrected from its output. `CONFIG_WATCHDOG` is already declared at root `Kconfig:685`. The inconsistent license marks were recorded as an incidental finding.
- After external review and independent re-review, v3.5 and v3.6:
  - The roadmap is settled: FreeRTOS (S2+S4) then RT-Thread (S5a) are required. ThreadX (and RTX5/NuttX) is S5b and deferred.
  - Timer and ISR contract closed: `_from_isr` is T/I-safe, `event_queue.h` exports `event_queue_enqueue_isr` for `event_publish_common(..., from_isr=true)`, `event_timer.c:457-460,657-660` and `event_queue.c:97-99` use a short sleep when `ZEPL_OS_TIMER_RUNS_IN_ISR == 0`, and the four simulated-ISR tests are closed.
  - Object lifetime closed: `zepl_os_{thread,mutex,sem,msgq,timer}_deinit()` (all safe on an all-zero uninitialized control block). `memset` or a second `init` while holding a lock, or before `deinit`, is forbidden. S3 waves 2b and 2d move the single `sys_log` and `sys_wdt` locks out of the struct into static `DEFINE`. `sys_memory.c` keeps contiguous `pools[]` and `tracker` locks and uses `g_sys_mem_init_lock` plus a proper unlock and `deinit` so same-rank lock order stays monotonic, covering the 7-plus module and service sites.
  - Queues with no peek closed: `wait_data` is a binary notify semaphore (max = 1) plus a non-empty recheck, which removes the counting-semaphore livelock. `ZEPL_OS_MSGQ_STORAGE_SIZE` is an integer constant expression, includes the RT-Thread per-message header, and covers `sys_timer.c:132`, `event_system.c:33`, `ipc_service.h:202-206`, and `event_queue_init`.
  - Interface and type corrections: `zepl_os_thread_id_t` and `zepl_os_thread_get_id` (including the not-created and destroyed return contract and six public-header anchors), a single-argument thread entry plus a trampoline, `zepl_os_atomic_cas` passes the old value by value, `zepl_os_slab_free` drops the extra address-of, `zepl_os_dwork_fn_t` was added, `zepl_platform_reboot(type)`, `#include <errno.h>` before the `#ifndef` fallbacks, and tables 5 through 10 were recounted as exactly 64 functions.
  - Boundary rules and the prototype gained `__ASSERT_NO_MSG`, `SYS_REBOOT_*`, `BOOT_UPGRADE_*`, `WDT_FLAG_RESET_SOC`, `WDT_OPT_NONE`, and `device_is_ready`, and the counts were measured again.

## 11. Change log

**Table 19. Change log**

| Version | Date | Summary |
| --- | --- | --- |
| v3.6 implementation amendment | 2026-12-06 | The Owner changed the G2 board to `nucleo_f767zi` (D16) and added the OSAL-013 64-plus-5 interface list and the 11-step porting-guide draft. The freeze review history is unchanged |
| v3.6 | 2026-12-06 | Closed the independent re-review 3C/3M/3m and the two difference-review release conditions (contiguous lock order in `sys_memory.c`, and all-zero `deinit` as a safe no-op). Accepted and frozen |
| v3.5 | 2026-12-06 | Closed the external review 3C/5M/2m. Settled the FreeRTOS plus RT-Thread roadmap. ThreadX deferred |
| v3.4 | 2026-12-06 | Added reviewer notes for the external review, kept the prototype, and corrected counts. Waiting for external review and freeze |
| v3.3 | 2026-12-06 | Handled round 3 conditions and Minor items, and filled the map from the read-only prototype. Waiting for Owner spot check and freeze |
| v3.2 | 2026-12-06 | Revised from round 2. Round 3 was a conditional pass |
| v3.1 | 2026-12-06 | Revised from round 1. Round 2 failed |
| v3.0 | 2026-12-06 | Re-argued from the current code. Round 1 failed |
| v2.0 | 2026-05-22 | Narrowed to RTOS only. Not implemented |

## 12. Notes kept from the external review

This section stays as the historical external-review baseline (originally drafted for v3.4; the text is now v3.6). The review target path was `docs/superpowers/specs/2026-12-06-OSAL-cross-platform-design.md`. The code baseline is main@c033b72 on branch `feature/osal`. That draft changed no C/H, build, or test file. The draft directory `docs/superpowers/` is gitignored. This file started as the controlled publication of that frozen draft (sha256 prefix `42976a6dad7d`). The 2026-12-06 implementation amendment changes only the G2 board and adds the porting-guide draft. It does not rewrite the review history in this section.

### 12.1 How strong the evidence is

Facts in the document were checked to three levels. Keep them apart. See table 20.

**Table 20. Evidence levels**

| Level | Meaning | Where |
| --- | --- | --- |
| Measured by the controller | The controller ran the command on this machine. The command and exit code can be repeated | Counts in table 1, the prototype result in section 6 S0, document gates |
| Checked by an agent | A read-only agent inventoried the source, or a research agent checked official repositories. The controller sampled part of that | Table 2, code anchors in section 2.2 (round 1 sampled 42, and 41 held), RTOS facts in table 4 |
| Inferred or not measured | No measurement yet. A later stage checks it | A1 through A8 in table 3 |

### 12.2 Edits that did not get another independent review

Internal independent review ran for 3 rounds, which is the cap. After round 3 the controller revised the text without another independent review. Check these points.

1. The type list in section 4.4, plus `ZEPL_OS_STACK_ARRAY_DEFINE`, `ZEPL_OS_SEM_DEFINE`, `ZEPL_LOG_LEVEL_*`, and the four byte-order functions.
2. Section 4.6 item 3: how the 9 Zephyr `CONFIG_*` symbols in the neutral set are handled, and why `CONFIG_WATCHDOG` does not get another capability macro.
3. Section 4.9: `zepl_test.h` is in `tests/compat/` and is introduced in S1.
4. Table 12 in section 4.11: the two MCUboot hooks.
5. Section 6 S0: the nine rule classes, `--audit`, the exemption list of six pseudo `CONFIG` macros, and the counts quoted from the prototype.
6. v3.4 corrections: pseudo `CONFIG` macros went from 5 to 6, adding `CONFIG_SYS_MEMORY_DEBUG`. Reboot call sites went from 3 to 4.

### 12.3 Suggested focus

- Whether G1 and G2 are reachable as written: any contradiction among the neutral set, the whitelist, and the nine rules, or any definition that makes the goal unreachable. That is the failure type that came back in all three internal rounds.

