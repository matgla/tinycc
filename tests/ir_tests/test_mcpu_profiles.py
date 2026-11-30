"""-mcpu=CORE picks the core's architecture (it used to fall through to the
generic -m handler and be dropped), and the 32-bit instructions every M
profile has are encoded on ARMv6-M / v8-M Baseline:

  - -mcpu=cortex-m23 is -march=armv8-m.base, cortex-m0plus armv6-m, cortex-m4
    armv7e-m, cortex-m33 the default armv8-m.main (same object as no flag);
    an unknown core is an error; -march wins over -mcpu, with a warning;
  - BL, MRS, MSR, DMB, DSB, ISB are in ARMv6-M's 32-bit set, the unconditional
    B.W (T4) in v8-M Baseline: a call, a tail call and the barriers compile
    there (they failed with "missing features: t32").
"""

import pytest

from test_at_min_max import TCC, _compile, _errors, _insns

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

FLAGS = ("-O1", "-fno-pic", "-mno-sb-relative-got", "-fno-module-local-calls")

CALLS = r"""
int g(int);
int call(int x) { return g(x) + 1; }
int tail(int x) { return g(x); }
unsigned lz(unsigned x) { return __builtin_clz(x); }
void barriers(void) { __asm__ volatile("dmb\n dsb\n isb" ::: "memory"); }
unsigned primask(void) { unsigned r; __asm__ volatile("mrs %0, primask" : "=r"(r)); return r; }
"""


def test_m23_baseline(tmp_path):
    proc, obj = _compile(tmp_path, CALLS, "-mcpu=cortex-m23", *FLAGS)
    assert proc.returncode == 0, proc.stderr
    assert "bl" in _insns(obj, "call")
    assert "b.w" in _insns(obj, "tail") or "bl" in _insns(obj, "tail")
    # no CLZ on Baseline: the libgcc helper
    lz = _insns(obj, "lz")
    assert "clz" not in lz and ("bl" in lz or "b.w" in lz), lz
    assert {"dmb", "dsb", "isb"} <= set(_insns(obj, "barriers"))
    assert "mrs" in _insns(obj, "primask")


def test_m0plus_v6m(tmp_path):
    proc, obj = _compile(tmp_path, "int g(int);\nint call(int x) { return g(x) + 1; }\n", "-mcpu=cortex-m0plus", *FLAGS)
    assert proc.returncode == 0, proc.stderr
    assert "bl" in _insns(obj, "call")


def test_clz_follows_the_core(tmp_path):
    body = "unsigned lz(unsigned x) { return __builtin_clz(x); }\n"
    for cpu, has in (("cortex-m33", True), ("cortex-m4", True), ("cortex-m23", False)):
        proc, obj = _compile(tmp_path, body, f"-mcpu={cpu}", *FLAGS)
        assert proc.returncode == 0, (cpu, proc.stderr)
        assert ("clz" in _insns(obj, "lz")) == has, cpu


def test_m33_is_the_default(tmp_path):
    a, oa = _compile(tmp_path, CALLS, *FLAGS, name="a.c")
    da = oa.read_bytes()
    b, ob = _compile(tmp_path, CALLS, "-mcpu=cortex-m33", *FLAGS, name="a.c")
    assert a.returncode == 0 and b.returncode == 0
    assert ob.read_bytes() == da


def test_unknown_core(tmp_path):
    proc, _ = _compile(tmp_path, "int x;\n", "-mcpu=cortex-q99")
    assert "unknown -mcpu=cortex-q99" in _errors(proc), proc.stderr


def test_march_wins(tmp_path):
    proc, obj = _compile(tmp_path, "unsigned lz(unsigned x) { return __builtin_clz(x); }\n", "-mcpu=cortex-m23",
                         "-march=armv8-m.main", *FLAGS)
    assert proc.returncode == 0, proc.stderr
    assert "-mcpu=cortex-m23 conflicts with -march=armv8-m.main: using -march" in proc.stderr
    assert "clz" in _insns(obj, "lz")
    proc, _ = _compile(tmp_path, "int x;\n", "-mcpu=cortex-m33", "-march=armv8-m.main+dsp")
    assert "conflicts" not in proc.stderr
