#!/usr/bin/env python3
"""The x86_64 test gate (docs/plans/x86_64_target.md, step 2).

Runs the IR execution suite and the GCC torture suite natively with
x86_64-tcc (pytest --target=x86_64) and compares the set of passing tests with
tests/ir_tests/x86_64_baseline.txt:

  * a test in the baseline that no longer passes fails the gate;
  * new passes are listed -- `--update` records them as the new floor;
  * the exclusion list (tests/ir_tests/x86_64_exclusions.txt) may only shrink:
    --update refuses a baseline taken with more exclusions than the last one.

  scripts/x86_64_gate.py                 # run, compare, summary per suite/level
  scripts/x86_64_gate.py --update        # ... and keep the new floor
  scripts/x86_64_gate.py -- -k hello     # extra pytest arguments

GCC torture sources: GCC_TORTURE_PATH, or the gcc-testsuite submodule
(`make download-gcc-tests`); without either the torture suite is skipped and
the gate says so.  Needs x86_64-tcc and x86_64-libtcc1.a
(`make x86_64-tcc && make -C lib CROSS_TARGET=x86_64`).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from collections import defaultdict
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent
IR = TOP / "tests" / "ir_tests"
BASELINE = IR / "x86_64_baseline.txt"
EXCLUSIONS = IR / "x86_64_exclusions.txt"
SUITES = ["test_qemu.py", "test_gcc_torture_ir.py", "test_x86_64_abi.py"]
LEVEL_RE = re.compile(r"-(O[0-3s])\]$|_(O[0-3s])\]$|(O[0-3s])\]$")


def count_exclusions():
    n = 0
    for line in EXCLUSIONS.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            n += 1
    return n


def read_baseline():
    if not BASELINE.exists():
        return set(), None
    passing, excl = set(), None
    for line in BASELINE.read_text().splitlines():
        m = re.match(r"# exclusions: (\d+)", line)
        if m:
            excl = int(m.group(1))
        elif line and not line.startswith("#"):
            passing.add(line)
    return passing, excl


def write_baseline(passing, excl):
    lines = [
        "# Tests passing on x86_64 (scripts/x86_64_gate.py --update).  Generated;",
        "# the gate fails when one of them stops passing.",
        f"# exclusions: {excl}",
        f"# passing: {len(passing)}",
    ]
    BASELINE.write_text("\n".join(lines + sorted(passing)) + "\n")


def run_pytest(junit, jobs, extra):
    py = os.environ.get("PYTHON", sys.executable)
    cmd = [py, "-m", "pytest", *SUITES, "--target=x86_64", "-q", "-p", "no:cacheprovider",
           f"--junitxml={junit}", "-o", "junit_family=xunit1"]
    if jobs != "1":
        cmd += ["-n", jobs, "--dist", "worksteal"]
    cmd += extra
    env = dict(os.environ, TCC_TEST_TARGET="x86_64")
    print("+", " ".join(cmd), flush=True)
    return subprocess.run(cmd, cwd=IR, env=env).returncode


SLOW_SKIPS = set()


def parse_junit(junit):
    """{test id: 'pass'|'fail'|'skip'}; test id = FILE::NAME."""
    out = {}
    for tc in ET.parse(junit).getroot().iter("testcase"):
        cls = tc.get("classname", "")
        mod = cls.split(".")[0] + ".py"
        tid = f"{mod}::{tc.get('name')}"
        skipped = tc.find("skipped")
        if skipped is not None:
            # A sanitized build leaves its slowest tests out: not judged.
            if "ASan/valgrind" in (skipped.get("message") or "") + (skipped.text or ""):
                SLOW_SKIPS.add(tid)
            out[tid] = "skip"
        elif tc.find("failure") is not None or tc.find("error") is not None:
            out[tid] = "fail"
        else:
            out[tid] = "pass"
    return out


SUITE_NAMES = {
    "test_qemu_execution": "IR programs",
    "test_gcc_execute_ir": "GCC torture execute",
    "test_gcc_compile_ir": "GCC torture compile",
    "test_x86_64_abi": "SysV interop with gcc",
}


def group_of(tid):
    mod, name = tid.split("::", 1)
    func = name.split("[", 1)[0]
    m = LEVEL_RE.search(name)
    level = next((g for g in m.groups() if g), "-") if m else "-"
    return SUITE_NAMES.get(func, f"{mod} (other)"), level


def summary(results):
    table = defaultdict(lambda: [0, 0, 0])  # pass, fail, skip
    for tid, st in results.items():
        row = table[group_of(tid)]
        row[{"pass": 0, "fail": 1, "skip": 2}[st]] += 1
    width = max([len(f) for f, _ in table] + [10])
    print(f"\n{'suite'.ljust(width)}  level   pass   fail   skip")
    for (func, level), (p, f, s) in sorted(table.items()):
        print(f"{func.ljust(width)}  {level:5} {p:6} {f:6} {s:6}")
    tot = [sum(r[i] for r in table.values()) for i in range(3)]
    print(f"{'total'.ljust(width)}        {tot[0]:6} {tot[1]:6} {tot[2]:6}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--update", action="store_true", help="record the passing set as the new floor")
    ap.add_argument("--accept-regressions", action="store_true",
                    help="with --update: allow tests to leave the baseline (say why in the commit)")
    ap.add_argument("-j", default="auto", help="pytest-xdist workers (1 = no xdist)")
    ap.add_argument("--junit", help="reuse this JUnit XML instead of running pytest")
    ap.add_argument("pytest_args", nargs="*", help="extra pytest arguments (after --)")
    a = ap.parse_args()

    for need in (TOP / "x86_64-tcc", TOP / "x86_64-libtcc1.a"):
        if not need.exists():
            sys.exit(f"missing {need}: make x86_64-tcc && make -C lib CROSS_TARGET=x86_64")
    torture = Path(os.environ.get("GCC_TORTURE_PATH",
                                  TOP / "tests/gcctestsuite/gcc-testsuite/gcc/testsuite/gcc.c-torture"))
    if not torture.exists():
        print(f"note: no GCC torture sources at {torture}: that suite is skipped "
              "(set GCC_TORTURE_PATH or run `make download-gcc-tests`)", flush=True)

    if a.junit:
        results = parse_junit(a.junit)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            junit = Path(tmp) / "x86_64.xml"
            run_pytest(junit, a.j, a.pytest_args)
            if not junit.exists():
                sys.exit("pytest produced no report")
            results = parse_junit(junit)

    summary(results)
    passing = {t for t, s in results.items() if s == "pass"}
    base, base_excl = read_baseline()
    excl = count_exclusions()
    # TCC_TEST_LEVELS / TCC_TEST_FULL (tests/ir_tests/conftest.py): `make test`
    # runs a subset of the levels, which is as partial as a -k.
    subset = os.environ.get("TCC_TEST_LEVELS", "all").strip() not in ("", "all")
    partial = bool(a.pytest_args) or subset
    # A partial run (-k ..., some levels) only judges the tests it ran.
    judged = (base & set(results) if partial else base) - SLOW_SKIPS
    regressed = sorted(t for t in judged if t not in passing)
    new = sorted(passing - base)

    print(f"\nbaseline: {len(base)} passing; now {len(passing)} passing"
          f" ({len(new)} new, {len(regressed)} regressed); exclusions {excl}"
          + (f" (baseline {base_excl})" if base_excl is not None else ""))
    for t in regressed[:50]:
        print(f"  REGRESSED {t}")
    if len(regressed) > 50:
        print(f"  ... and {len(regressed) - 50} more")

    if SLOW_SKIPS:
        print(f"  {len(SLOW_SKIPS)} tests skipped under ASan/valgrind, not judged")

    if a.update:
        if SLOW_SKIPS:
            sys.exit("--update needs a build without ASan/valgrind")
        if partial:
            sys.exit("--update needs a full run (no extra pytest arguments, TCC_TEST_LEVELS=all)")
        if regressed and not a.accept_regressions:
            sys.exit("not updating: tests regressed (--accept-regressions to drop them anyway)")
        if base_excl is not None and excl > base_excl:
            sys.exit(f"not updating: exclusions grew {base_excl} -> {excl}; the list may only shrink")
        write_baseline(passing, excl)
        print(f"baseline updated: {len(passing)} passing")
        return 0
    if new:
        print(f"  {len(new)} new passes -- `scripts/x86_64_gate.py --update` keeps them")
    return 1 if regressed else 0


if __name__ == "__main__":
    sys.exit(main())
