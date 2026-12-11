#!/usr/bin/env python3
"""OSAL 边界检查。

对应冻结设计 v3.6 §6 S0（OSAL-001）。只读扫描中立集 C/H，不修改源码。

用法（在仓库根目录执行）::

    python scripts/check_osal_boundary.py --write-baseline
    python scripts/check_osal_boundary.py --ratchet
    python scripts/check_osal_boundary.py --goal
    python scripts/check_osal_boundary.py --audit
    python scripts/check_osal_boundary.py --self-test

``--ratchet`` 对原文计数（含注释），按文件、按类别对照基线，只许减少不许增加。
``--goal`` 先去掉注释与字符串再匹配，要求中立集命中为 0。
``--audit`` 使用与 ``--goal`` 相同的去注释文本，要求每个不同符号都在映射表中。

退出码：0 通过；1 发现违规；2 用法或环境错误。
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from collections import Counter, OrderedDict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from osal_boundary_map import SYMBOL_MAP  # noqa: E402

# 平台文件白名单（设计稿 §4.1）。文件级登记：整份中立或整份平台。
# 尚未拆出的 ``*_zephyr.c`` 先登记，避免 2e 波创建后漏进中立集。
WHITELIST = frozenset(
    {
        "src/app/app_shell.c",
        "src/app/app_version.c",
        "src/app/app_kv_zephyr.c",
        "src/app/app_main_zephyr.c",
        "src/modules/connectivity/connectivity_shell.c",
        "src/modules/factory/factory_mode_shell.c",
        "src/modules/provisioning/provisioning_shell.c",
        "src/modules/remote_ops/remote_ops_shell.c",
        "src/modules/ota/ota_transport_mcuboot.c",
        "src/modules/ota/ota_transport_mcumgr_smp.c",
        "src/modules/connectivity/connectivity_backend_wifi.c",
        "src/modules/connectivity/connectivity_backend_ethernet.c",
        "src/modules/connectivity/connectivity_backend_cellular.c",
        "src/modules_examples/example_module_gpio.c",
        "src/modules_examples/example_module_uart.c",
        "src/services/sys_diag_zephyr.c",
        "src/services/sys_log_zephyr.c",
        "src/services/sys_memory_zephyr.c",
        "src/services/sys_watchdog_zephyr.c",
    }
)

# 中立集内的业务模块目录（设计稿 §4.1）。module_manager 源文件直接位于 src/modules/。
NEUTRAL_MODULE_DIRS = frozenset(
    {
        "ipc_service",
        "recovery",
        "feature_gate",
        "provisioning",
        "connectivity",
        "ota",
        "factory",
        "remote_ops",
    }
)

NEUTRAL_EXAMPLES = frozenset(
    {
        "example_module_a.c",
        "example_module_b.c",
        "example_module_ipc.c",
        "example_module_multi_dep.c",
    }
)

# 没有 Kconfig 定义的伪 CONFIG 宏（设计稿 §2.6、D15）。只豁免，不修改定义。
PSEUDO_CONFIG = frozenset(
    {
        "CONFIG_EVENT_DEBUG_TRACK_COUNT",
        "CONFIG_EVENT_QUEUE_HIGH_WATERMARK",
        "CONFIG_EVENT_SYSTEM_LOG_MINIMAL",
        "CONFIG_MODULE_MAX_EVENT_SUBSCRIPTIONS",
        "CONFIG_MODULE_MANAGER_COMPAT_NO_AUTO_INIT",
        "CONFIG_SYS_MEMORY_DEBUG",
    }
)

# 前缀规则会误中的 Zeplod 自有标识符。
EXCEPTIONS = frozenset({"boot_name"})

SUBSYSTEM_PREFIXES = (
    "shell_",
    "SHELL_",
    "DT_",
    "DEVICE_DT_",
    "settings_",
    "boot_",
    "mgmt_",
    "img_mgmt_",
    "net_",
    "wifi_",
    "pm_device_",
    "flash_",
    "SEGGER_RTT_",
)
SUBSYSTEM_NAMES = ("sys_reboot", "wdt_install_timeout", "wdt_setup", "wdt_feed", "device_is_ready")

RULES: OrderedDict[str, re.Pattern[str]] = OrderedDict(
    [
        ("1_zephyr_include", re.compile(r"#\s*include\s*<zephyr/([^>]+)>")),
        ("2_kern_symbol", re.compile(r"\b(k_[a-z0-9_]+|irq_lock|irq_unlock)\b")),
        ("3_time_byteswap", re.compile(r"\b(sys_(?:timepoint|clock|get_le|put_le)[a-z0-9_]*)")),
        ("4_zephyr_type", re.compile(r"\b(atomic_t|atomic_val_t)\b|\b(struct\s+device)\b")),
        (
            "5_zephyr_macro",
            re.compile(
                r"\b(K_[A-Z0-9_]+|SYS_INIT|IS_ENABLED|BUILD_ASSERT|__ASSERT(?:_NO_MSG)?|ARG_UNUSED|"
                r"CONTAINER_OF|ARRAY_SIZE|__aligned|__noinit|ATOMIC_INIT|MIN|MAX|BIT|"
                r"SYS_REBOOT_[A-Z0-9_]+|BOOT_UPGRADE_[A-Z0-9_]+|WDT_FLAG_RESET_SOC|WDT_OPT_NONE)\b"
            ),
        ),
        ("6_log", re.compile(r"\b(LOG_[A-Z0-9_]+)")),
        ("7_atomic_call", re.compile(r"\b(atomic_[a-z0-9_]+)\s*\(")),
        (
            "8_subsystem",
            re.compile(
                r"\b((?:%s)[A-Za-z0-9_]*|%s)\b|\bprintk\s*\("
                % ("|".join(re.escape(p) for p in SUBSYSTEM_PREFIXES), "|".join(SUBSYSTEM_NAMES))
            ),
        ),
        ("9_external_config", re.compile(r"\b(CONFIG_[A-Z0-9_]+)\b")),
    ]
)

CATEGORIES = tuple(RULES)
MAP_KINDS = frozenset({"osal", "hook", "exception"})
DEFAULT_BASELINE = Path("scripts/osal_boundary_baseline.json")

# 文件 -> 类别 -> 出现次数
FileCounts = dict[str, dict[str, int]]


def repo_root() -> Path:
    """返回 git 工作树根目录。"""
    result = subprocess.run(
        ["git", "rev-parse", "--show-toplevel"],
        capture_output=True,
        check=False,
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr.decode("utf-8", errors="replace").strip() or "git rev-parse failed")
    return Path(result.stdout.decode("utf-8", errors="replace").strip())


def git_ls_files(root: Path, *paths: str) -> list[str]:
    """列出已跟踪与未忽略的未跟踪文件，使用正斜杠路径。"""
    result = subprocess.run(
        ["git", "ls-files", "-co", "--exclude-standard", "--", *paths],
        cwd=root,
        capture_output=True,
        check=False,
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr.decode("utf-8", errors="replace").strip() or "git ls-files failed")
    text = result.stdout.decode("utf-8", errors="replace")
    return [line.strip().replace("\\", "/") for line in text.splitlines() if line.strip()]


def is_neutral(path: str) -> bool:
    """判断路径是否属于中立集且不在平台白名单内。

    只接受 ``.c`` / ``.h``。Zephyr 与 FreeRTOS port 目录、``tests/compat/`` 不属于中立集。
    """
    if not path.endswith((".c", ".h")):
        return False
    if path in WHITELIST or path.startswith("tests/compat/"):
        return False
    if path.startswith("include/zeplod/zepl_os/port/zephyr/"):
        return False
    if path.startswith("include/zeplod/zepl_os/port/freertos/"):
        return False
    if path.startswith(("src/core/", "src/data_bus/", "src/services/", "src/app/")):
        return True
    if path.startswith("src/osal/"):
        rest = path[len("src/osal/") :]
        return "/" not in rest or rest.startswith("common/")
    if path.startswith("src/modules/"):
        parts = path.split("/")
        if len(parts) == 3:
            return parts[2].startswith("module_manager")
        return len(parts) > 3 and parts[2] in NEUTRAL_MODULE_DIRS
    if path.startswith("src/modules_examples/"):
        return path.rsplit("/", 1)[-1] in NEUTRAL_EXAMPLES
    if path.startswith("include/zeplod/"):
        return True
    if path.startswith("tests/"):
        return True
    return False


def kconfig_symbols(root: Path) -> set[str]:
    """从仓库内 Kconfig 文件导出 Zeplod 自有符号名（不含 ``CONFIG_`` 前缀）。"""
    symbols: set[str] = set()
    pattern = re.compile(r"\s*(?:menuconfig|config)\s+([A-Z0-9_]+)")
    for path in git_ls_files(root):
        if re.search(r"(^|/)Kconfig[^/]*$", path) is None:
            continue
        text = (root / path).read_text(encoding="utf-8", errors="replace")
        for line in text.splitlines():
            match = pattern.match(line)
            if match:
                symbols.add(match.group(1))
    return symbols


def strip_comments_and_strings(code: str) -> str:
    """去掉块注释、行注释与字符串字面量，供 ``--goal`` / ``--audit`` 使用。"""
    code = re.sub(r"/\*.*?\*/", " ", code, flags=re.S)
    code = re.sub(r"//[^\n]*", " ", code)
    return re.sub(r'"(?:\\.|[^"\\\n])*"', '""', code)


def token_of(match: re.Match[str]) -> str:
    """取捕获到的符号；``printk`` 与 ``struct device`` 保留原型的分组口径。"""
    if match.group(1):
        return re.sub(r"\s+", "", match.group(1))
    return match.group(0)


def iter_hits(code: str, own_symbols: set[str]) -> list[tuple[str, str]]:
    """返回 (类别, 符号) 列表。自有 CONFIG、伪 CONFIG 与登记例外不计。"""
    found: list[tuple[str, str]] = []
    for name, pattern in RULES.items():
        for match in pattern.finditer(code):
            token = token_of(match)
            if token in EXCEPTIONS:
                continue
            if name == "9_external_config":
                if len(token) > 7 and token[7:] in own_symbols:
                    continue
                if token in PSEUDO_CONFIG:
                    continue
            found.append((name, token))
    return found


def scan_texts(texts: dict[str, str], own_symbols: set[str], strip: bool) -> tuple[FileCounts, Counter[str]]:
    """扫描给定路径到源码的映射。返回每文件计数与全局符号计数。"""
    per_file: FileCounts = {}
    distinct: Counter[str] = Counter()
    for path in sorted(texts):
        code = strip_comments_and_strings(texts[path]) if strip else texts[path]
        counts: Counter[str] = Counter()
        for category, token in iter_hits(code, own_symbols):
            counts[category] += 1
            distinct[f"{category}\0{token}"] += 1
        if counts:
            per_file[path] = {key: counts[key] for key in CATEGORIES if counts[key]}
    return per_file, distinct


def load_texts(root: Path, paths: list[str]) -> dict[str, str]:
    """读取中立集文件原文。"""
    texts: dict[str, str] = {}
    for path in paths:
        texts[path] = (root / path).read_text(encoding="utf-8", errors="replace")
    return texts


def neutral_paths(root: Path) -> list[str]:
    """列出当前工作树中的中立集 C/H。"""
    return [path for path in git_ls_files(root, "src", "include", "tests") if is_neutral(path)]


def category_totals(per_file: FileCounts) -> dict[str, int]:
    """按类别汇总出现次数。"""
    totals = {name: 0 for name in CATEGORIES}
    for counts in per_file.values():
        for name, count in counts.items():
            totals[name] += count
    return totals


def distinct_by_category(distinct: Counter[str]) -> dict[str, Counter[str]]:
    """把 ``类别\\0符号`` 计数拆回各类别。"""
    grouped: dict[str, Counter[str]] = {name: Counter() for name in CATEGORIES}
    for key, count in distinct.items():
        category, token = key.split("\0", 1)
        grouped[category][token] = count
    return grouped


def print_distinct(grouped: dict[str, Counter[str]]) -> None:
    """打印各类别的不同符号个数与总次数。"""
    for name in CATEGORIES:
        counter = grouped[name]
        print(f"## {name} distinct={len(counter)} total={sum(counter.values())}")


def baseline_path(root: Path, override: Path | None) -> Path:
    """解析基线文件路径。"""
    if override is None:
        return root / DEFAULT_BASELINE
    return override if override.is_absolute() else root / override


def load_baseline(path: Path) -> FileCounts:
    """读取棘轮基线。缺文件时抛出 FileNotFoundError。"""
    data = json.loads(path.read_text(encoding="utf-8"))
    files = data.get("files", {})
    parsed: FileCounts = {}
    for rel, counts in files.items():
        parsed[str(rel).replace("\\", "/")] = {str(key): int(value) for key, value in counts.items()}
    return parsed


def write_baseline(path: Path, per_file: FileCounts, neutral_count: int) -> None:
    """写出按文件、按类别的原文计数基线。"""
    payload = {
        "version": 1,
        "mode": "ratchet",
        "neutral_file_count": neutral_count,
        "note": "Raw text counts including comments. Current counts must not exceed these values.",
        "totals": category_totals(per_file),
        "files": per_file,
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    encoded = json.dumps(payload, indent=2, ensure_ascii=False, sort_keys=True) + "\n"
    path.write_bytes(encoded.encode("utf-8"))


def compare_ratchet(baseline: FileCounts, current: FileCounts) -> list[str]:
    """返回相对基线增加的 ``文件 类别 基线 当前`` 行。"""
    increases: list[str] = []
    paths = sorted(set(baseline) | set(current))
    for path in paths:
        base_counts = baseline.get(path, {})
        cur_counts = current.get(path, {})
        for category in sorted(set(base_counts) | set(cur_counts)):
            old = int(base_counts.get(category, 0))
            new = int(cur_counts.get(category, 0))
            if new > old:
                increases.append(f"{path} {category} baseline={old} current={new}")
    return increases


def unmapped_symbols(grouped: dict[str, Counter[str]]) -> list[str]:
    """返回未登记或种类非法的符号。"""
    missing: list[str] = []
    for category in CATEGORIES:
        table = SYMBOL_MAP.get(category, {})
        for token in sorted(grouped[category]):
            entry = table.get(token)
            if entry is None:
                missing.append(f"{category} {token} unmapped")
                continue
            kind = entry[0]
            if kind not in MAP_KINDS or not entry[1]:
                missing.append(f"{category} {token} invalid-mapping")
    return missing


def validate_map_shape() -> list[str]:
    """检查映射表覆盖全部类别且种类合法。"""
    problems: list[str] = []
    for category in CATEGORIES:
        table = SYMBOL_MAP.get(category)
        if not table:
            problems.append(f"map missing category {category}")
            continue
        for token, entry in table.items():
            if len(entry) != 2 or entry[0] not in MAP_KINDS or not entry[1]:
                problems.append(f"invalid entry {category} {token}")
    return problems


def configure_stdout() -> None:
    """让 Windows 控制台按 UTF-8 输出。"""
    reconfigure = getattr(sys.stdout, "reconfigure", None)
    if reconfigure is not None:
        reconfigure(encoding="utf-8", errors="replace")


def cmd_write_baseline(root: Path, path: Path, allow_increase: bool) -> int:
    """采集原文计数并写基线。已有基线若会放宽，则拒绝，除非显式允许。"""
    paths = neutral_paths(root)
    per_file, _distinct = scan_texts(load_texts(root, paths), kconfig_symbols(root), strip=False)
    if path.is_file() and not allow_increase:
        increases = compare_ratchet(load_baseline(path), per_file)
        if increases:
            print(f"refusing to loosen baseline {path}:")
            for line in increases:
                print(f"  {line}")
            print("pass --allow-increase only after an Owner accepts the new ceiling")
            return 1
    write_baseline(path, per_file, len(paths))
    totals = category_totals(per_file)
    print(f"wrote {path}")
    print(f"neutral_files={len(paths)}")
    for name in CATEGORIES:
        print(f"  {name}={totals[name]}")
    return 0


def cmd_ratchet(root: Path, path: Path) -> int:
    """对照基线，出现次数增加则失败。"""
    if not path.is_file():
        print(f"baseline not found: {path}")
        print("run: python scripts/check_osal_boundary.py --write-baseline")
        return 2
    paths = neutral_paths(root)
    per_file, _distinct = scan_texts(load_texts(root, paths), kconfig_symbols(root), strip=False)
    increases = compare_ratchet(load_baseline(path), per_file)
    totals = category_totals(per_file)
    print(f"ratchet neutral_files={len(paths)} violations={len(increases)}")
    for name in CATEGORIES:
        print(f"  {name}={totals[name]}")
    if increases:
        print("increases:")
        for line in increases:
            print(f"  {line}")
        return 1
    print("ratchet passed")
    return 0


def cmd_goal(root: Path) -> int:
    """去注释后中立集必须为零命中。"""
    paths = neutral_paths(root)
    per_file, distinct = scan_texts(load_texts(root, paths), kconfig_symbols(root), strip=True)
    grouped = distinct_by_category(distinct)
    print(f"goal neutral_files={len(paths)}")
    print_distinct(grouped)
    total = sum(category_totals(per_file).values())
    if total != 0:
        print(f"goal not reached: hits={total}")
        return 1
    print("goal passed")
    return 0


def cmd_audit(root: Path) -> int:
    """每个去注释后的不同符号都必须已登记。"""
    problems = validate_map_shape()
    paths = neutral_paths(root)
    _per_file, distinct = scan_texts(load_texts(root, paths), kconfig_symbols(root), strip=True)
    grouped = distinct_by_category(distinct)
    problems.extend(unmapped_symbols(grouped))
    print(f"audit neutral_files={len(paths)}")
    print_distinct(grouped)
    if problems:
        print(f"audit failed: {len(problems)}")
        for line in problems:
            print(f"  {line}")
        return 1
    print("audit passed")
    return 0


def self_test() -> int:
    """不依赖工作树的规则自测。"""
    failures: list[str] = []

    def check(condition: bool, message: str) -> None:
        if not condition:
            failures.append(message)

    check(is_neutral("src/core/event_system.c"), "core should be neutral")
    check(not is_neutral("src/app/app_shell.c"), "shell whitelist")
    check(is_neutral("include/zeplod/zepl_os/zepl_os.h"), "public osal header")
    check(not is_neutral("include/zeplod/zepl_os/port/zephyr/zepl_os_zephyr.h"), "zephyr port header")
    check(not is_neutral("include/zeplod/zepl_os/port/freertos/zepl_os_freertos.h"), "freertos port header")
    check(is_neutral("src/osal/common/join.c"), "osal common")
    check(is_neutral("src/osal/zepl_start.c"), "osal top-level")
    check(not is_neutral("src/osal/port/freertos/thread.c"), "freertos port")
    check(is_neutral("src/modules/module_manager.c"), "module_manager file")
    check(is_neutral("src/modules/ota/ota_module.c"), "ota module")
    check(not is_neutral("src/modules/ota/ota_transport_mcuboot.c"), "ota transport whitelist")
    check(is_neutral("src/modules_examples/example_module_a.c"), "neutral example")
    check(not is_neutral("src/modules_examples/example_module_gpio.c"), "gpio example whitelist")
    check(not is_neutral("tests/compat/zepl_test.h"), "compat excluded")
    check(is_neutral("tests/osal/test_thread.c"), "osal tests")
    check(not is_neutral("src/other/foo.c"), "unknown tree")
    check(not is_neutral("src/services/sys_watchdog_zephyr.c"), "planned zephyr split")

    own = {"EVENT_SYSTEM"}
    raw = "/* k_sleep(K_MSEC(1)); */\nCONFIG_EVENT_SYSTEM\nCONFIG_SYS_MEMORY_DEBUG\nboot_name\n"
    raw_hits = iter_hits(raw, own)
    check(("2_kern_symbol", "k_sleep") in raw_hits, "ratchet counts comments")
    check(("5_zephyr_macro", "K_MSEC") in raw_hits, "ratchet counts macros in comments")
    check(all(token != "CONFIG_EVENT_SYSTEM" for _cat, token in raw_hits), "own config excluded")
    check(all(token != "CONFIG_SYS_MEMORY_DEBUG" for _cat, token in raw_hits), "pseudo config excluded")
    check(all(token != "boot_name" for _cat, token in raw_hits), "boot_name excluded")
    stripped_hits = iter_hits(strip_comments_and_strings(raw), own)
    check(stripped_hits == [], "goal ignores comments, own config, pseudo config, boot_name")

    comment_only = {"a.c": "/* CONFIG_APPLICATION_INIT k_mutex_lock */"}
    _files, distinct = scan_texts(comment_only, set(), strip=True)
    check(not distinct, "stripped comment has no hit")
    files, _distinct = scan_texts(comment_only, set(), strip=False)
    check(files.get("a.c", {}).get("2_kern_symbol") == 1, "raw comment counts kernel symbol")

    increases = compare_ratchet({"a.c": {"2_kern_symbol": 1}}, {"a.c": {"2_kern_symbol": 2}})
    check(len(increases) == 1, "increase detected")
    check(compare_ratchet({"a.c": {"2_kern_symbol": 2}}, {"a.c": {"2_kern_symbol": 1}}) == [], "decrease allowed")
    check(
        compare_ratchet({}, {"new.c": {"6_log": 1}}) != [],
        "new file hit is an increase",
    )

    grouped = distinct_by_category(Counter({"2_kern_symbol\0k_not_a_real_api": 1}))
    check(any("unmapped" in item for item in unmapped_symbols(grouped)), "unknown symbol fails audit")
    known = distinct_by_category(Counter({"2_kern_symbol\0k_sleep": 1}))
    check(unmapped_symbols(known) == [], "registered symbol passes audit")
    check(validate_map_shape() == [], "shipped map shape")
    for category, table in SYMBOL_MAP.items():
        check(category in CATEGORIES, f"unexpected map category {category}")
        check(len(table) > 0, f"empty map {category}")

    struct_hits = iter_hits("struct device dev;", set())
    check(("4_zephyr_type", "struct device") in struct_hits, "struct device token")
    printk_hits = iter_hits("printk(\"x\");", set())
    check(("8_subsystem", "printk(") in printk_hits, "printk token")

    if failures:
        print(f"self-test failed: {len(failures)}")
        for item in failures:
            print(f"  {item}")
        return 1
    print("self-test passed")
    return 0


def build_parser() -> argparse.ArgumentParser:
    """构造互斥的运行模式。"""
    parser = argparse.ArgumentParser(description="Check the OSAL neutral-set boundary.")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--ratchet", action="store_true", help="fail if any per-file category count increases")
    mode.add_argument("--goal", action="store_true", help="fail unless the stripped neutral set has zero hits")
    mode.add_argument("--audit", action="store_true", help="fail if any stripped symbol lacks a mapping")
    mode.add_argument("--write-baseline", action="store_true", help="write the raw-count ratchet baseline")
    mode.add_argument("--self-test", action="store_true", help="run in-memory rule checks")
    parser.add_argument("--baseline", type=Path, help="baseline JSON path (default: scripts/osal_boundary_baseline.json)")
    parser.add_argument(
        "--allow-increase",
        action="store_true",
        help="allow --write-baseline to raise an existing ceiling",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    """按模式执行边界检查。"""
    configure_stdout()
    args = build_parser().parse_args(argv)
    if args.self_test:
        return self_test()
    try:
        root = repo_root()
    except RuntimeError as exc:
        print(f"error: {exc}")
        return 2
    path = baseline_path(root, args.baseline)
    try:
        if args.write_baseline:
            return cmd_write_baseline(root, path, args.allow_increase)
        if args.ratchet:
            return cmd_ratchet(root, path)
        if args.goal:
            return cmd_goal(root)
        if args.audit:
            return cmd_audit(root)
    except (OSError, RuntimeError, json.JSONDecodeError, UnicodeError) as exc:
        print(f"error: {exc}")
        return 2
    print("no mode selected")
    return 2


if __name__ == "__main__":
    sys.exit(main())
