"""Textual IR (docs/ir_checks.md, "IR files"): a function written as IR and compiled back.

- what TCC_IR_SAVE writes compiles back to the same machine code, at every level;
- a hand-written body (no .counts: the loader works out the rest) compiles, and the checks find nothing;
- the interpreter and the verifier run on loaded IR: a pass broken on purpose is named."""

import os
import re
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent.parent
TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SRC = """\
#include <stdarg.h>
extern int sink(int);
extern int printf(const char *, ...);
struct S { short a; unsigned char b; int c; };
struct P { char c; int i; } __attribute__((packed));
union U { float f; unsigned u; };
static int counter = 3;
static const char msg[] = "n=%d\\n";
int table[4] = {1, 2, 3, 4};
static int helper(int x) { return x * 3 + counter; }
int sum(const int *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s = s + p[i];
  return s;
}
int calls(int x) { if (x > 3) return sink(x + 7) + helper(x); return x; }
void mem(struct S *s, int k) { s->c = k + s->a; s->b = (unsigned char)s->c; }
int packed(struct P *p) { return p->i + p->c; }
unsigned bits(union U u) { return u.u >> 23; }
long long wide(long long a, int b) { return a * b + (a >> 3); }
float fl(float a, float b) { return a > b ? a + b : a * b; }
double dbl(double a, int n) { while (n-- > 0) a = a * 0.5 + 1.0; return a; }
struct S ret(int k) { struct S s = {k, k, k}; return s; }
int sw(int k) { switch (k) { case 0: return 7; case 1: return 9; case 2: return 4; case 5: return 1; default: return -1; } }
int va(int n, ...) { va_list ap; va_start(ap, n); int s = 0; while (n--) s += va_arg(ap, int); va_end(ap); return s; }
void say(int n) { counter += n; printf(msg, table[n & 3] + counter); }
"""

HAND = """\
/* |a - b| + a */
__attribute__((tcc_ir)) int absdiff(int a, int b)
{
  0: CMP P0:i32, P1:i32;
  1: JUMPIF 4, cond(ge);
  2: SUB V0:i32, P1:i32, P0:i32;
  3: JUMP 5;
  4: SUB [target] V0:i32, P0:i32, P1:i32;
  5: ADD [target] T0:i32, V0:i32, P0:i32;
  6: RETURNVALUE T0:i32;
}
int main(void) { return absdiff(3, 10) == 10 && absdiff(10, 3) == 17 ? 0 : 1; }
"""


def compile_(src, tmp_path, *flags, **env):
    r = subprocess.run([str(TCC), "-B" + str(ROOT), "-ccompat", "-w", *flags, "-c", str(src), "-o",
                        str(tmp_path / (src.stem + ".o"))], env=dict(os.environ, **env), capture_output=True, text=True)
    return r


@pytest.fixture(scope="module", autouse=True)
def built_in(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("probe")
    (tmp / "p.c").write_text("int f(int a) { return a; }\n")
    r = compile_(tmp / "p.c", tmp, "-O1", TCC_IR_SAVE=str(tmp / "out"))
    if r.returncode or not (tmp / "out" / "f.c").exists():
        pytest.skip("compiled without CONFIG_debugenv")


def test_roundtrip(tmp_path):
    src = tmp_path / "t.c"
    src.write_text(SRC)
    r = subprocess.run([sys.executable, str(ROOT / "scripts" / "tir_roundtrip.py"), "-O", "0,1,2,s", "--list", str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0 and "differs" not in r.stdout and "unwritten" not in r.stdout, r.stdout + r.stderr
    m = re.match(r"same (\d+) of (\d+) functions", r.stdout)
    assert m and m.group(1) == m.group(2) and int(m.group(1)) >= 45, r.stdout


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
def test_hand_written(tmp_path, level):
    src = tmp_path / "h.c"
    src.write_text(HAND)
    r = compile_(src, tmp_path, level, TCC_IR_EXEC="60", TCC_IR_VERIFY="1")
    assert r.returncode == 0, r.stderr
    assert ": after " not in r.stderr, r.stderr


@pytest.mark.parametrize("broken", ["sra", "ssa:dce", "compact_temps"])
def test_checks_run_on_loaded_ir(tmp_path, broken):
    src = tmp_path / "h.c"
    src.write_text(HAND)
    r = compile_(src, tmp_path, "-O2", TCC_IR_EXEC="60", TCC_IR_VERIFY="1", TCC_IR_BREAK=broken)
    got = [line for line in r.stderr.splitlines() if ": after " in line]
    assert got and all(f"after {broken}:" in line for line in got), r.stderr


def test_errors_name_the_line(tmp_path):
    src = tmp_path / "e.c"
    src.write_text("__attribute__((tcc_ir)) int f(int a)\n{\n  0: ADD T0:i32, P0:i32;\n  1: RETURNVALUE T0:i32;\n}\n")
    r = compile_(src, tmp_path, "-O1")
    assert r.returncode != 0 and "e.c:3:" in r.stderr, r.stderr
