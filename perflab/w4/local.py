#!/usr/bin/env python3
"""本地自测工具：和评测机用同一个驱动、同一套流程，只是在你自己的机器上跑。

    python3 local.py check              对拍：多种规模、随机数据，和原版逐字节比较输出
    python3 local.py bench [轮数]        计时：评测规模下每种输入各跑若干轮，取最快一轮算加速比
    python3 local.py run [--base] [输入]  在评测规模下运行一次你的版本（--base：原版），打印耗时。
                                         输入是第几种输入（从 0 开始），本题只有一种时可省略。
                                         可以套上 perf，例如：perf stat python3 local.py run 0

编译器默认用 clang，可以用环境变量 CC 换；编译选项来自 harness/lab.json，可以用 CFLAGS 整个替换。
你的机器和评测机不同，这里的加速比只能作参考，以平台结果为准。
"""
import json
import os
import secrets
import shlex
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
HARNESS = HERE / "harness"
BUILD = HERE / ".build"


def compile_all(config):
    BUILD.mkdir(exist_ok=True)
    cc = os.environ.get("CC", "clang")
    cflags = shlex.split(os.environ["CFLAGS"]) if "CFLAGS" in os.environ else config["cflags"]
    subprocess.run([cc, "-O2", "-std=gnu17", "-pthread", "-I", str(HERE), "-I", str(HARNESS), str(HARNESS / "harness.c"),
                    "-o", str(BUILD / "harness"),
                    *(["-ldl"] if sys.platform.startswith("linux") else [])], check=True)
    targets = {"kernel": HERE / "kernel.c"}
    if (HERE / "kernel_base.c").exists():
        targets["base"] = HERE / "kernel_base.c"
    # 什么都不做的空函数：用它跑一遍驱动，测出加载程序、传回结果等固定开销，
    # bench 会从两边的耗时中扣除，和评测机一致
    (BUILD / "null.c").write_text("void run_kernel(void) {}\nvoid run_query(void) {}\n")
    targets["null"] = BUILD / "null.c"
    for name, source in targets.items():
        result = subprocess.run([cc, *cflags, "-I", str(HERE), str(source), "-o", str(BUILD / f"{name}.so"),
                                 *config["ldflags"]])
        if result.returncode != 0:
            sys.exit(f"编译 {source.name} 失败")
    return "base" in targets


def run(name, n, seed, args):
    """Run the harness once; return (seconds, stdout bytes)."""
    proc = subprocess.Popen([str(BUILD / "harness"), str(BUILD / f"{name}.so"), str(n), str(seed), *args],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    if proc.stdout.read(1) != b"R":
        proc.kill()
        sys.exit(f"驱动没有正常启动（n={n}）")
    proc.stdin.write(b"G")
    proc.stdin.flush()
    start = time.perf_counter()
    # 和评测机一样：读完结果帧（8 字节长度 + 内容）就停表，进程退出不计时
    header = proc.stdout.read(8)
    length = int.from_bytes(header, "little") if len(header) == 8 else -1
    payload = proc.stdout.read(length) if 0 <= length <= 64 << 20 else b""
    elapsed = time.perf_counter() - start
    output = header + payload + proc.stdout.read()
    code = proc.wait()
    if code != 0:
        sys.exit(f"{'你的程序' if name == 'kernel' else '基线'}异常退出，返回值 {code}"
                 f"（n={n}，种子 {seed}{'，参数 ' + ' '.join(args) if args else ''}）")
    if len(payload) != length:
        sys.exit(f"结果格式不对：标准输出被打乱了（n={n}）。调试信息请写到 stderr，不要写到 stdout。")
    return elapsed, output


def variants(config):
    return config.get("variants") or [{"name": "", "args": []}]


def check(config, has_base):
    for n in config["check_sizes"]:
        for variant in variants(config):
            for _ in range(config["check_seeds_per_size"]):
                seed = secrets.randbits(63) or 1
                _, got = run("kernel", n, seed, variant["args"])
                if has_base:
                    _, want = run("base", n, seed, variant["args"])
                    if got != want:
                        label = f"，{variant['name']}" if variant["name"] else ""
                        sys.exit(f"不一致：n={n}{label}，种子 {seed}")
        print(f"n={n} 通过")
    print("全部通过" if has_base else "全部跑完没有崩溃（本题没有发原版实现，对错以平台结果为准）")


def bench(config, runs):
    if "timing_size" not in config:
        sys.exit("本题不计速度")
    n = config["timing_size"]
    speedups = []
    for variant in variants(config):
        base, mine, null = [], [], []
        for _ in range(runs):
            seed = secrets.randbits(63) or 1
            null.append(run("null", n, seed, variant["args"])[0])
            t_base, want = run("base", n, seed, variant["args"])
            t_mine, got = run("kernel", n, seed, variant["args"])
            if got != want:
                sys.exit(f"计时输入上的输出与基线不一致（种子 {seed}）")
            base.append(t_base)
            mine.append(t_mine)
        overhead = min(null)
        speedups.append((min(base) - overhead) / (min(mine) - overhead))
        print(f"{variant['name'] or '评测输入'}：基线 {(min(base) - overhead) * 1000:.1f} ms，"
              f"你的 {(min(mine) - overhead) * 1000:.2f} ms，加速比 {speedups[-1]:.2f}×"
              f"（已扣除固定开销 {overhead * 1000:.2f} ms）")
    score = 1.0
    for s in speedups:
        score *= s
    score **= 1 / len(speedups)
    line = f"成绩 {score:.2f}×"
    if "pass_speedup" in config:
        line += f"（通过线 {config['pass_speedup']}×）"
    print(line)


def run_once(config, has_base, argv):
    if "timing_size" not in config:
        sys.exit("本题不计速度")
    name = "kernel"
    if "--base" in argv:
        if not has_base:
            sys.exit("本题没有发原版实现")
        name, argv = "base", [a for a in argv if a != "--base"]
    choices = variants(config)
    if len(argv) > 1 or (not argv and len(choices) > 1):
        names = "、".join(f"{i}={v['name']}" for i, v in enumerate(choices))
        sys.exit(f"请指定一种输入：{names}")
    index = int(argv[0]) if argv else 0
    if not 0 <= index < len(choices):
        sys.exit(f"没有第 {index} 种输入")
    seconds, _ = run(name, config["timing_size"], secrets.randbits(63) or 1, choices[index]["args"])
    label = f"（{choices[index]['name']}）" if choices[index]["name"] else ""
    print(f"{'原版' if name == 'base' else '你的版本'}{label}：{seconds * 1000:.2f} ms")


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("check", "bench", "run"):
        sys.exit(__doc__)
    config = json.loads((HARNESS / "lab.json").read_text())
    has_base = compile_all(config)
    if sys.argv[1] == "check":
        check(config, has_base)
    elif sys.argv[1] == "bench":
        bench(config, int(sys.argv[2]) if len(sys.argv) > 2 else config.get("timing_runs", 5))
    else:
        run_once(config, has_base, sys.argv[2:])


if __name__ == "__main__":
    main()
