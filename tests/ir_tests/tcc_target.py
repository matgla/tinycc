"""Which target the IR tests run for (docs/plans/x86_64_target.md, step 2).

    armv8m  (default)  armv8m-tcc, linked against newlib, run in QEMU
    x86_64             x86_64-tcc compiles AND links (glibc), the binary runs
                       on this host -- no emulation

Selected with pytest's --target (conftest.py), which exports TCC_TEST_TARGET
so xdist workers and helper scripts (run.py) see the same choice.
"""
import os
from pathlib import Path

TARGETS = ("armv8m", "x86_64")
TEST_TARGET = os.environ.get("TCC_TEST_TARGET", "armv8m")
if TEST_TARGET not in TARGETS:
    raise SystemExit(f"TCC_TEST_TARGET={TEST_TARGET!r}: want one of {TARGETS}")

IR_TESTS = Path(__file__).resolve().parent
ROOT = IR_TESTS.parents[1]  # the tinycc tree

IS_X86_64 = TEST_TARGET == "x86_64"
TARGET_COMPILER = ROOT / f"{TEST_TARGET}-tcc"
TARGET_RUNTIME = ROOT / f"{TEST_TARGET}-libtcc1.a"

# What x86_64-tcc needs besides the sources: its own include/ (stdarg.h, ...)
# before the host's glibc headers, the test directory for the tests' local
# headers, -B for x86_64-libtcc1.a.
X86_64_FLAGS = (f"-B{ROOT}", f"-I{ROOT}/include", f"-I{IR_TESTS}")
