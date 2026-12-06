# Zeplod 当前工作

<!-- 治理入口：只放当前目标、冻结基线、活动项与稳定引用。详细事实留在权威源，不在此复制第二套状态。 -->

## 目标与基线

- 目标与授权范围：为框架引入 OS 抽象层（OSAL），实施路线图为 **S0（护栏与基线）→ S1（OSAL 公共头 + Zephyr port + 一致性测试）→ S2（FreeRTOS OSAL 薄片验证）→ S3（框架迁移）→ S4（FreeRTOS 全框架接入）→ S5a（RT-Thread 全框架接入与 G3 复验）**；**ThreadX（及 CMSIS-RTX5、NuttX）暂缓不排期**。工作分支 `feature/osal`，基于 `main@c033b72`。
- 禁止事项：**严禁覆盖/回退 `zephyr_config.env`**；**未经另行明确授权不得 `git push` 或修改 `.github/workflows/ci.yml`**（D8）。
- 冻结方案基线：**已冻结基准 v3.6**（源稿 sha256 前 12 位 `42976a6dad7d`）。2026-12-06 Owner 施工修订已写入受控副本：G2 对比板改为 `nucleo_f767zi`（D16），并补入 OSAL-013 移植指南初稿。评审史不改写。

## 必做区（清空即交付）

S0 与 S1 必做项已清空：`OSAL-002`、`OSAL-010`、`OSAL-011`、`OSAL-012`、`OSAL-013`。证据在完成记录。

下一阶段是 **S2 FreeRTOS OSAL 薄片**（`OSAL-020`～`OSAL-022`）。本轮不开始。先实测 A2、A4、A5、A7、A8；任一假设不成立立刻停手，不得进入 **S3**。S3 完成并达 `--goal == 0` 后才推进 **S4** 与 **S5a**。

## 必要入口

- 完成记录：[docs/04-记录/完成记录.md](docs/04-记录/完成记录.md)（`OSAL-001`、`OSAL-002`、`OSAL-003`、`OSAL-010`～`OSAL-013` 已验收）
- 受控基线：[28-OSAL跨平台适配设计.md](docs/zh-CN/20-架构设计/28-OSAL跨平台适配设计.md)（v3.6 加 2026-12-06 施工修订；源稿 sha256 前 12 位 `42976a6dad7d`）
- 冻结设计稿（本地草稿，已由 `OSAL-003` 发布）：[2026-12-06-OSAL-cross-platform-design.md](file:///D:/Projects/shared/Zeplod/docs/superpowers/specs/2026-12-06-OSAL-cross-platform-design.md)
- 边界规则只读原型：[2026-12-06-osal-boundary-prototype.py](file:///D:/Projects/shared/Zeplod/docs/superpowers/specs/2026-12-06-osal-boundary-prototype.py)
- 项目规范：[AGENTS.md](file:///D:/Projects/shared/Zeplod/AGENTS.md)
- 评审与变更记录：设计稿 §9、§10、§11
- 顺带发现、未处理（非本设计范围）：根 `CMakeLists.txt:3` 标注 `GPL-3.0`，根 `Kconfig:2` 标注 `Apache-2.0`，许可证口径待 Owner 确认
