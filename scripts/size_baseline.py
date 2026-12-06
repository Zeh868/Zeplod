#!/usr/bin/env python3
"""默认应用的 --size 与函数数量基线。

对应冻结设计 v3.6 §6 OSAL-002 与 §7 G2。构建完成后采集，不修改源码。

用法（在仓库根目录执行）::

    python scripts/size_baseline.py --self-test
    python scripts/size_baseline.py --record --board nucleo_f767zi --build-dir build_size_nucleo_f767zi
    python scripts/size_baseline.py --compare --board nucleo_f767zi --build-dir build_size_nucleo_f767zi
    python scripts/size_baseline.py --check-complete

``--record`` 合并进 ``scripts/size_baseline.json``。G2 对比板是 ``nucleo_f767zi``
（512 KB SRAM，默认配置可编过）。``nucleo_f429zi`` 默认应用 SRAM 不足，不再作为对比板。
text/data/bss/dec 取自工具链 ``size`` 对 ``zephyr.elf`` 的输出（Zephyr 4.4 已去掉
ninja ``size`` 目标），相对基线变化不得超过 0.5%。
原业务/框架目标文件的函数符号数必须相同；``src/osal/`` 下的对象（含
``zepl_os_thread_trampoline``）单独计数，不计入该总数。

退出码：0 通过；1 超出阈值或基线不完整；2 用法或采集错误。
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

SIZE_ITEMS = ("text", "data", "bss", "dec")
REQUIRED_BOARDS = ("native_sim", "qemu_riscv32", "nucleo_f767zi")
G2_BOARD = "nucleo_f767zi"
DEFAULT_BASELINE = Path("scripts/size_baseline.json")
# 0.5% = 5/1000，用整数比较避免浮点边界误差。
RATIO_NUM = 5
RATIO_DEN = 1000
FUNC_TYPES = frozenset({"T", "t", "W", "w"})
TRAMPOLINE = "zepl_os_thread_trampoline"
OBJ_SUFFIXES = {".o", ".obj"}


def configure_stdout() -> None:
    """让 Windows 控制台按 UTF-8 输出。"""
    reconfigure = getattr(sys.stdout, "reconfigure", None)
    if reconfigure is not None:
        reconfigure(encoding="utf-8", errors="replace")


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


def git_identity(root: Path) -> dict[str, object]:
    """记录 HEAD 与工作树是否有未提交改动，不记录文件名。"""
    head = subprocess.run(
        ["git", "rev-parse", "HEAD"],
        cwd=root,
        capture_output=True,
        check=False,
    )
    status = subprocess.run(
        ["git", "status", "--porcelain"],
        cwd=root,
        capture_output=True,
        check=False,
    )
    if head.returncode != 0 or status.returncode != 0:
        raise RuntimeError("git identity failed")
    return {
        "git_head": head.stdout.decode("utf-8", errors="replace").strip(),
        "git_dirty": bool(status.stdout.strip()),
    }


def parse_size_output(text: str) -> dict[str, int]:
    """从 ``size`` 目标输出中取出 text/data/bss/dec。"""
    lines = text.splitlines()
    for index, line in enumerate(lines):
        headers = line.split()
        if not {"text", "data", "bss", "dec"}.issubset(headers):
            continue
        positions = {name: headers.index(name) for name in SIZE_ITEMS}
        for follower in lines[index + 1 :]:
            cols = follower.split()
            if len(cols) <= max(positions.values()):
                continue
            if not cols[positions["text"]].isdigit():
                continue
            return {name: int(cols[positions[name]]) for name in SIZE_ITEMS}
    raise ValueError("unrecognized size output")


def parse_nm_functions(text: str) -> list[str]:
    """返回 GNU nm 输出中的已定义函数符号名。"""
    names: list[str] = []
    for line in text.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        if len(parts) >= 3 and all(ch in "0123456789abcdefABCDEF" for ch in parts[0]):
            symbol_type, name = parts[1], parts[2]
        elif len(parts[0]) == 1:
            symbol_type, name = parts[0], parts[1]
        else:
            continue
        if symbol_type in FUNC_TYPES:
            names.append(name)
    return names


def count_framework_functions(names: list[str]) -> tuple[int, int]:
    """框架函数数不含统一跳板；跳板另计。"""
    trampolines = sum(1 for name in names if name == TRAMPOLINE)
    return len(names) - trampolines, trampolines


def classify_object(relative: str) -> str:
    """把 app.dir 内的对象路径分成 framework 或 osal。"""
    path = relative.replace("\\", "/")
    if path.startswith("src/osal/") or "/src/osal/" in f"/{path}":
        return "osal"
    return "framework"


def within_size_ratio(old: int, new: int) -> bool:
    """判断变化是否不超过 0.5%。基线为 0 时只接受仍为 0。"""
    if old == 0:
        return new == 0
    return abs(new - old) * RATIO_DEN <= abs(old) * RATIO_NUM


def find_nm(build_dir: Path) -> Path:
    """从 CMakeCache 读取 CMAKE_NM，不把绝对路径写入基线。"""
    cache = build_dir / "CMakeCache.txt"
    if not cache.is_file():
        raise RuntimeError(f"CMakeCache.txt not found under {build_dir.name}")
    for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line.startswith("CMAKE_NM:"):
            continue
        value = line.split("=", 1)[1].strip()
        candidate = Path(value)
        if candidate.is_file():
            return candidate
    raise RuntimeError(f"CMAKE_NM is missing in {build_dir.name}")


def app_objects(build_dir: Path) -> tuple[list[Path], list[Path]]:
    """列出默认应用目标中的框架对象与 OSAL 对象。"""
    candidates = (
        build_dir / "CMakeFiles" / "app.dir",
        build_dir / "zephyr" / "CMakeFiles" / "app.dir",
    )
    app_dir = next((path for path in candidates if path.is_dir()), None)
    if app_dir is None:
        raise RuntimeError(f"app.dir not found under {build_dir.name}")
    framework: list[Path] = []
    osal: list[Path] = []
    for obj in sorted(app_dir.rglob("*")):
        if not obj.is_file() or obj.suffix.lower() not in OBJ_SUFFIXES:
            continue
        kind = classify_object(obj.relative_to(app_dir).as_posix())
        if kind == "osal":
            osal.append(obj)
        else:
            framework.append(obj)
    if not framework and not osal:
        raise RuntimeError(f"no application objects under {build_dir.name}")
    return framework, osal


def zephyr_version(build_dir: Path) -> str:
    """从生成的 version.h 取出版本字符串，不记录路径。"""
    header = build_dir / "zephyr" / "include" / "generated" / "zephyr" / "version.h"
    if not header.is_file():
        raise RuntimeError(f"zephyr version.h not found under {build_dir.name}")
    version = ""
    build = ""
    for line in header.read_text(encoding="utf-8", errors="replace").splitlines():
        if "KERNEL_VERSION_STRING" in line and line.strip().startswith("#define"):
            version = line.split(None, 2)[-1].strip().strip('"')
        elif line.strip().startswith("#define BUILD_VERSION"):
            build = line.split(None, 2)[-1].strip().strip('"')
    if not version:
        raise RuntimeError(f"KERNEL_VERSION_STRING missing under {build_dir.name}")
    if build:
        return f"{version} ({build})"
    return version


def size_tool_name(nm_name: str) -> str:
    """由 nm 文件名推出同目录的 size 文件名。"""
    if nm_name in {"nm", "nm.exe"}:
        return "size.exe" if nm_name.endswith(".exe") else "size"
    if nm_name.endswith("-nm.exe"):
        return nm_name[: -len("-nm.exe")] + "-size.exe"
    if nm_name.endswith("-nm"):
        return nm_name[: -len("-nm")] + "-size"
    raise ValueError(f"cannot derive size tool from {nm_name}")


def size_tool_from_nm(nm_tool: Path) -> Path:
    """由 CMAKE_NM 推出同目录的 GNU size。本机 Zephyr 4.4 已无 ninja ``size`` 目标。"""
    try:
        candidate = nm_tool.with_name(size_tool_name(nm_tool.name))
    except ValueError as exc:
        raise RuntimeError(str(exc)) from exc
    if not candidate.is_file():
        raise RuntimeError(f"size tool not found beside {nm_tool.name}")
    return candidate


def run_size(build_dir: Path, nm_tool: Path) -> dict[str, int]:
    """对 ``zephyr.elf`` 运行工具链 size，解析 text/data/bss/dec。"""
    elf = build_dir / "zephyr" / "zephyr.elf"
    tool = size_tool_from_nm(nm_tool)
    result = subprocess.run(
        [str(tool), str(elf)],
        capture_output=True,
        check=False,
    )
    text = result.stdout.decode("utf-8", errors="replace") + result.stderr.decode("utf-8", errors="replace")
    if result.returncode != 0:
        tail = " ".join(text.split())[-240:]
        raise RuntimeError(f"size failed in {build_dir.name} (exit {result.returncode}): {tail}")
    return parse_size_output(text)


def count_objects(nm_tool: Path, objects: list[Path]) -> tuple[int, int]:
    """返回 (函数符号数, trampoline 出现次数)。"""
    functions = 0
    trampolines = 0
    for obj in objects:
        result = subprocess.run(
            [str(nm_tool), "--defined-only", str(obj)],
            capture_output=True,
            check=False,
        )
        if result.returncode != 0:
            raise RuntimeError(f"nm failed for {obj.name} (exit {result.returncode})")
        names = parse_nm_functions(result.stdout.decode("utf-8", errors="replace"))
        added, jumps = count_framework_functions(names)
        functions += added
        trampolines += jumps
    return functions, trampolines


def collect_board(build_dir: Path, board: str, identity: dict[str, object]) -> dict[str, object]:
    """采集一块板的 size 与函数计数。"""
    elf = build_dir / "zephyr" / "zephyr.elf"
    if not elf.is_file():
        raise RuntimeError(f"zephyr.elf not found under {build_dir.name}")
    nm_tool = find_nm(build_dir)
    framework, osal = app_objects(build_dir)
    framework_count, framework_trampoline = count_objects(nm_tool, framework)
    osal_count, osal_trampoline = count_objects(nm_tool, osal)
    record: dict[str, object] = {
        "status": "collected",
        "build_dir": build_dir.name,
        "nm_tool": nm_tool.name,
        "size": run_size(build_dir, nm_tool),
        "framework_objects": len(framework),
        "framework_function_symbols": framework_count,
        "osal_objects": len(osal),
        "osal_function_symbols": osal_count,
        "trampoline_symbols": framework_trampoline + osal_trampoline,
        "zephyr_version": zephyr_version(build_dir),
    }
    record.update(identity)
    if board == G2_BOARD:
        record["g2_compare"] = True
    return record


def load_baseline(path: Path) -> dict[str, object]:
    """读取已有基线；不存在时返回空结构。"""
    if not path.is_file():
        return {"version": 1, "threshold_ratio": "0.005", "g2_board": G2_BOARD, "boards": {}}
    data = json.loads(path.read_text(encoding="utf-8"))
    data.setdefault("boards", {})
    return data


def write_baseline(path: Path, data: dict[str, object]) -> None:
    """以 LF、UTF-8 写基线，不写入本机绝对路径。"""
    encoded = json.dumps(data, indent=2, ensure_ascii=False, sort_keys=True) + "\n"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(encoded.encode("utf-8"))


def resolve_dir(root: Path, build_dir: Path) -> Path:
    """把构建目录解析为绝对路径，但基线里只保留目录名。"""
    return build_dir if build_dir.is_absolute() else root / build_dir


def cmd_record(root: Path, path: Path, board: str, build_dir: Path) -> int:
    """采集并合并一块板的基线。"""
    identity = git_identity(root)
    record = collect_board(resolve_dir(root, build_dir), board, identity)
    data = load_baseline(path)
    boards = data.setdefault("boards", {})
    if not isinstance(boards, dict):
        raise RuntimeError("baseline boards field is invalid")
    boards[board] = record
    data["version"] = 1
    data["threshold_ratio"] = "0.005"
    data["g2_board"] = G2_BOARD
    write_baseline(path, data)
    size = record["size"]
    assert isinstance(size, dict)
    print(f"recorded {board} -> {path.name}")
    print(
        "size "
        + " ".join(f"{name}={size[name]}" for name in SIZE_ITEMS)
        + f" framework_functions={record['framework_function_symbols']}"
        + f" osal_functions={record['osal_function_symbols']}"
        + f" trampoline={record['trampoline_symbols']}"
    )
    return 0


def cmd_compare(root: Path, path: Path, board: str, build_dir: Path) -> int:
    """按 G2 规则对比一块板。只有 nucleo_f767zi 是阶段门禁。"""
    if not path.is_file():
        print(f"baseline not found: {path.name}")
        return 2
    data = load_baseline(path)
    boards = data.get("boards", {})
    if not isinstance(boards, dict) or board not in boards:
        print(f"no baseline for {board}")
        return 2
    baseline = boards[board]
    if not isinstance(baseline, dict) or baseline.get("status") != "collected":
        print(f"baseline for {board} is not collected")
        return 2
    current = collect_board(resolve_dir(root, build_dir), board, git_identity(root))
    problems: list[str] = []
    base_size = baseline.get("size", {})
    cur_size = current["size"]
    if not isinstance(base_size, dict) or not isinstance(cur_size, dict):
        print("size records are invalid")
        return 2
    for name in SIZE_ITEMS:
        old = int(base_size[name])
        new = int(cur_size[name])
        if not within_size_ratio(old, new):
            problems.append(f"size {name} baseline={old} current={new} exceeds 0.5%")
    old_funcs = int(baseline["framework_function_symbols"])
    new_funcs = int(current["framework_function_symbols"])
    if old_funcs != new_funcs:
        problems.append(f"framework functions baseline={old_funcs} current={new_funcs}")
    print(f"compare {board} problems={len(problems)} trampoline={current['trampoline_symbols']}")
    for line in problems:
        print(f"  {line}")
    if problems:
        return 1
    print("compare passed")
    return 0


def cmd_check_complete(path: Path) -> int:
    """三块快照板都必须已采集。"""
    data = load_baseline(path) if path.is_file() else {"boards": {}}
    boards = data.get("boards", {})
    missing: list[str] = []
    if not isinstance(boards, dict):
        print("baseline boards field is invalid")
        return 2
    for board in REQUIRED_BOARDS:
        record = boards.get(board)
        if not isinstance(record, dict) or record.get("status") != "collected":
            missing.append(board)
    if missing:
        print("incomplete baseline: " + ", ".join(missing))
        return 1
    print("size baseline complete: " + ", ".join(REQUIRED_BOARDS))
    return 0


def self_test() -> int:
    """不依赖工具链的解析与阈值自测。"""
    failures: list[str] = []

    def check(condition: bool, message: str) -> None:
        if not condition:
            failures.append(message)

    sample = "\n".join(
        [
            "[1/1] size zephyr.elf",
            "   text\tdata\tbss\tdec\thex\tfilename",
            "  1000\t20\t300\t1320\t528\tzephyr.elf",
        ]
    )
    parsed = parse_size_output(sample)
    check(parsed == {"text": 1000, "data": 20, "bss": 300, "dec": 1320}, "parse size")
    names = parse_nm_functions("00000000 T app_main\n00000000 t hidden\n         U other\n00000000 W zepl_os_thread_trampoline\n")
    check(names == ["app_main", "hidden", TRAMPOLINE], "parse nm")
    counted, jumps = count_framework_functions(names)
    check(counted == 2 and jumps == 1, "trampoline excluded from framework count")
    check(size_tool_name("riscv64-zephyr-elf-nm.exe") == "riscv64-zephyr-elf-size.exe", "prefixed nm")
    check(size_tool_name("nm") == "size", "host nm")
    check(classify_object("src/core/event_system.c.obj") == "framework", "framework object")
    check(classify_object("src/osal/port/zephyr/trampoline.c.obj") == "osal", "osal object")
    check(within_size_ratio(1000, 1005), "0.5 percent inclusive")
    check(not within_size_ratio(1000, 1006), "over 0.5 percent")
    check(within_size_ratio(0, 0), "zero stays zero")
    check(not within_size_ratio(0, 1), "zero cannot grow")
    check(RATIO_NUM * 2 == 10 and RATIO_DEN == 1000, "ratio is 0.5 percent")
    check(G2_BOARD == "nucleo_f767zi" and G2_BOARD in REQUIRED_BOARDS, "g2 board")

    if failures:
        print(f"self-test failed: {len(failures)}")
        for item in failures:
            print(f"  {item}")
        return 1
    print("self-test passed")
    return 0


def build_parser() -> argparse.ArgumentParser:
    """构造互斥运行模式。"""
    parser = argparse.ArgumentParser(description="Record or compare default-app size baselines.")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--record", action="store_true", help="collect one board into the baseline")
    mode.add_argument("--compare", action="store_true", help="compare one board against the baseline")
    mode.add_argument("--check-complete", action="store_true", help="require native_sim, qemu_riscv32, and nucleo_f767zi")
    mode.add_argument("--self-test", action="store_true", help="run parser checks without a toolchain")
    parser.add_argument("--board", choices=REQUIRED_BOARDS, help="board name")
    parser.add_argument("--build-dir", type=Path, help="existing west build directory")
    parser.add_argument("--baseline", type=Path, help="baseline JSON path")
    return parser


def main(argv: list[str] | None = None) -> int:
    """按模式采集或对比规模基线。"""
    configure_stdout()
    args = build_parser().parse_args(argv)
    if args.self_test:
        return self_test()
    try:
        root = repo_root()
    except RuntimeError as exc:
        print(f"error: {exc}")
        return 2
    path = args.baseline if args.baseline and args.baseline.is_absolute() else root / (args.baseline or DEFAULT_BASELINE)
    try:
        if args.check_complete:
            return cmd_check_complete(path)
        if not args.board or args.build_dir is None:
            print("error: --board and --build-dir are required")
            return 2
        if args.record:
            return cmd_record(root, path, args.board, args.build_dir)
        if args.compare:
            return cmd_compare(root, path, args.board, args.build_dir)
    except (OSError, RuntimeError, json.JSONDecodeError, ValueError, KeyError) as exc:
        print(f"error: {exc}")
        return 2
    print("no mode selected")
    return 2


if __name__ == "__main__":
    sys.exit(main())
