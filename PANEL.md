# Zeplod 当前工作

<!-- 治理入口：只放当前目标、冻结基线、活动项与稳定引用。详细事实留在权威源，不在此复制第二套状态。 -->

## 目标与基线

- 目标与授权范围：为框架引入 OS 抽象层（OSAL），实施路线图为 **S0（护栏与基线）→ S1（OSAL 公共头 + Zephyr port + 一致性测试）→ S2（FreeRTOS OSAL 薄片验证）→ S3（框架迁移）→ S4（FreeRTOS 全框架接入）→ S5a（RT-Thread 全框架接入与 G3 复验）**；**ThreadX（及 CMSIS-RTX5、NuttX）暂缓不排期**。工作分支 `feature/osal`，基于 `main@c033b72`。
- 禁止事项：**严禁覆盖/回退用户未提交的 `zephyr_config.env`**；**未经 Owner 另行明确授权不得执行 `git commit`、`git push` 或修改 `.github/workflows/ci.yml`**（D8）。
- 冻结方案基线：**已冻结基准 v3.6**（sha256 前 12 位 `42976a6dad7d`）。已完成 3 轮内部前置评审、外部评审（3C/5M/2m 整改至 v3.5）、独立复审（3C/3M/3m 整改至 v3.6）及独立差异复审（「有条件通过」2 项解除条件已全部补全并核验冻结）。

## 必做区（清空即交付）

- [ ] `OSAL-002` [P0] 规模基线未关闭：`scripts/size_baseline.json` 已有 `native_sim`（Zephyr 4.4.2，text/data/bss/dec=148156/720/227310/376186，框架函数 526）与 `qemu_riscv32`（Zephyr 4.4.99，148464/536/230276/379276，框架函数 524）。`nucleo_f429zi` 默认应用链接失败（RAM 溢出 31892 字节；`kheap__system_heap` 0x10054；SRAM 区 0x30000），G2 对比基线未写入
- [ ] `OSAL-010` [P1] 公共头已落在 `include/zeplod/zepl_os/`（64 个内核函数 + 5 个延迟工作）。边界 `--ratchet`/`--audit` 仍与冻结计数一致。Doxygen 未跑
- [ ] `OSAL-011` [P1] Zephyr port 与根 CMake/Kconfig 已登记。线程跳板在 `src/osal/port/zephyr/zepl_os_zephyr_thread.c`（中立集外的一个 .c）
- [ ] `OSAL-012` [P1] `qemu_riscv32` 默认测试配置已跑通：`osal_conformance` 5/5，日志末行 `PROJECT EXECUTION SUCCESSFUL`。`native_sim` 与官方 `prj_test_extensions.conf` 矩阵未跑
- [ ] `OSAL-013` [P1] 在 OSAL-003 建立的文档中补全接口清单与移植指南初稿

> 阶段推进门控：S1 全绿后先做 **S2（FreeRTOS OSAL 薄片：OSAL-020 ~ OSAL-022）** 实测验证前置假设 A2、A4、A5、A7、A8；任一假设不成立立刻停手回报，不得进入 **S3**。S3 完成并达 `--goal == 0` 后推进 **S4（FreeRTOS 全框架）** 与 **S5a（RT-Thread 全框架与 G3 复验）**。

## 必要入口

- 完成记录：[docs/04-记录/完成记录.md](docs/04-记录/完成记录.md)（`OSAL-001`、`OSAL-003` 已验收）
- 受控基线：[28-OSAL跨平台适配设计.md](docs/zh-CN/20-架构设计/28-OSAL跨平台适配设计.md)（v3.6，sha256 前 12 位 `42976a6dad7d`）
- 冻结设计稿（本地草稿，已由 `OSAL-003` 发布）：[2026-12-06-OSAL-cross-platform-design.md](file:///D:/Projects/shared/Zeplod/docs/superpowers/specs/2026-12-06-OSAL-cross-platform-design.md)
- 边界规则只读原型：[2026-12-06-osal-boundary-prototype.py](file:///D:/Projects/shared/Zeplod/docs/superpowers/specs/2026-12-06-osal-boundary-prototype.py)
- 项目规范：[AGENTS.md](file:///D:/Projects/shared/Zeplod/AGENTS.md)
- 评审与变更记录：设计稿 §9、§10、§11
- 顺带发现、未处理（非本设计范围）：根 `CMakeLists.txt:3` 标注 `GPL-3.0`，根 `Kconfig:2` 标注 `Apache-2.0`，许可证口径待 Owner 确认
