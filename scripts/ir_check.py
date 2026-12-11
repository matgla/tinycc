#!/usr/bin/env python3
"""Compile a corpus with the IR interpreter and verifier on and collect what they say (docs/ir_checks.md).

    scripts/ir_check.py [-O 1,2,s] [-n INPUTS] [-j JOBS] [--shard K/N] [--summary] FILE_OR_DIR...

Exit code 1 when a pass changed what a function does or left malformed IR behind."""
import argparse
import collections
import concurrent.futures
import os
import pathlib
import re
import resource
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
KNOWN = ROOT / "tests/formal/ir_check_known.txt"


def run(job):
    src, opt, args = job
    env = dict(os.environ, TCC_IR_EXEC=str(args.inputs), TCC_IR_VERIFY=str(args.verify), TCC_IR_EXEC_VERBOSE="1")
    # a directory of its own: module interfaces are written next to the object
    with tempfile.TemporaryDirectory() as tmp:
        cmd = [str(args.tcc), "-B" + str(ROOT), "-w", "-ccompat", "-O" + opt, "-c", str(src), "-o", tmp + "/x.o"]
        cmd += args.flag
        try:
            p = subprocess.run(cmd, env=env, capture_output=True, timeout=args.timeout, text=True, errors="replace",
                               preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_AS, (args.mem << 20, args.mem << 20)))
            return src, opt, p.returncode, p.stderr
        except subprocess.TimeoutExpired as e:
            return src, opt, "timeout", (e.stderr or b"").decode(errors="replace")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="+", type=pathlib.Path)
    ap.add_argument("-O", default="1,2,s", help="levels")
    ap.add_argument("-n", "--inputs", type=int, default=40)
    ap.add_argument("--verify", type=int, default=1)
    ap.add_argument("-j", type=int, default=min(8, os.cpu_count() // 2))
    ap.add_argument("--tcc", type=pathlib.Path, default=ROOT / "armv8m-tcc")
    ap.add_argument("--timeout", type=int, default=120)
    ap.add_argument("--mem", type=int, default=768, help="MiB of address space for one compile")
    ap.add_argument("--flag", action="append", default=[], help="one more compiler argument")
    ap.add_argument("--summary", action="store_true", help="count by pass, do not list")
    ap.add_argument("--alias", action="store_true", help="also differences seen only with equal pointers")
    ap.add_argument("--all", action="store_true", help="also what tests/formal/ir_check_known.txt lists")
    ap.add_argument("--shard", default="0/1", help="K/N: only every N-th compile, starting at the K-th (from 0)")
    args = ap.parse_args()
    files = []
    for p in args.paths:
        files += sorted(p.rglob("*.c")) if p.is_dir() else [p]
    jobs = [(f, o, args) for f in files for o in args.O.split(",")]
    k, n = map(int, args.shard.split("/"))
    jobs = jobs[k::n]
    total, why, by_pass, lines, broken = collections.Counter(), collections.Counter(), collections.Counter(), [], []
    rejected = equal = 0
    with concurrent.futures.ThreadPoolExecutor(args.j) as ex:
        for src, opt, rc, err in ex.map(run, jobs):
            rejected += rc != 0
            if rc == "timeout" or (isinstance(rc, int) and (rc < 0 or rc > 100)):
                broken.append("%s -O%s: %s" % (src, opt, "timeout" if rc == "timeout" else "signal/rc %s" % rc))
            for line in err.splitlines():
                m = re.search(r"unsupported: (.*)", line)
                if m:
                    why[m.group(1)] += 1
                m = re.match(r"(irexec|irverify): .*?: after ([^:]+(?::[^: ]+)?): (V\d)?", line)
                if m:
                    by_pass[m.group(1), m.group(2), m.group(3) or ""] += 1
                    lines.append("-O%s %s" % (opt, line))
            m = re.findall(r"irexec: total: (\d+) functions, (\d+) unsupported, (\d+) without.*?, (\d+) checks, (\d+)", err)
            if m:
                for k, v in zip(("functions", "unsupported", "no input", "checks", "differences"), m[-1]):
                    total[k] += int(v)
    known = set()
    if KNOWN.exists():
        known = {tuple(l.split("#")[0].split()) for l in KNOWN.read_text().splitlines() if l.split("#")[0].strip()}
    if not args.all:
        # `file:function pass`: what tests/formal/ir_check_known.txt explains
        def is_known(line):
            m = re.match(r"\S+ \w+: (?:.*/)?([^/]+): after (\S+): ", line)
            return m and (m.group(1), m.group(2)) in known
        for line in [x for x in lines if is_known(x)]:
            lines.remove(line)
            m = re.match(r"\S+ (\w+): .*?: after (\S+): (V\d)?", line)
            by_pass[m.group(1), m.group(2), m.group(3) or ""] -= 1
        by_pass = +by_pass
    if not args.alias:
        # mostly inputs in which pointers of different types are equal (C11 6.5p7)
        for line in [x for x in lines if "[pointers may be equal]" in x]:
            lines.remove(line)
            m = re.match(r"\S+ (\w+): .*?: after (\S+): (V\d)?", line)
            by_pass[m.group(1), m.group(2), m.group(3) or ""] -= 1
            equal += 1
        by_pass = +by_pass
    if not args.summary:
        print("\n".join(lines))
    for (tool, name, rule), n in by_pass.most_common():
        print("%6d  %s %s %s" % (n, tool, name, rule))
    print("unsupported: " + ", ".join("%s %d" % x for x in why.most_common(15)))
    print("\n".join(broken))
    if equal:
        print("%d differences with equal pointers left out (--alias)" % equal)
    print("%d compiles, %d failed: %s" % (len(jobs), rejected, ", ".join("%d %s" % (v, k) for k, v in total.items())))
    sys.exit(bool(by_pass))


if __name__ == "__main__":
    main()
