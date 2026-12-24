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


# declarations the writer once cut short, merged or wrote so that they did not load
DECLS = """\
struct __attribute__((aligned(16))) AlignedBf { unsigned a : 3; unsigned b : 5; };
struct BfMemberAlign { char c; int a : 3; int b __attribute__((aligned(8))); };
struct BfMemberAlign2 { char c; int a : 3 __attribute__((aligned(4))); short q __attribute__((packed)); };
typedef enum { RED, GREEN = 5 } color_t;
static int (*tab[2])(color_t, int);
static int (*one)(color_t);
typedef const volatile unsigned long long *cvullp_t;
extern int big(
  cvullp_t a0, cvullp_t a1, cvullp_t a2, cvullp_t a3, cvullp_t a4,
  cvullp_t a5, cvullp_t a6, cvullp_t a7, cvullp_t a8, cvullp_t a9,
  cvullp_t b0, cvullp_t b1, cvullp_t b2, cvullp_t b3, cvullp_t b4,
  cvullp_t b5, cvullp_t b6, cvullp_t b7, cvullp_t b8, cvullp_t b9,
  cvullp_t c0, cvullp_t c1, cvullp_t c2, cvullp_t c3, cvullp_t c4,
  cvullp_t c5, cvullp_t c6, cvullp_t c7, cvullp_t c8, cvullp_t c9);
int sz(struct AlignedBf s, struct BfMemberAlign t, struct BfMemberAlign2 u) { return s.a + sizeof s + t.b + u.q; }
int f(color_t c, int k) { return (int)c + k; }
int g(int x) { tab[0] = f; one = 0; return tab[0](x ? GREEN : RED, 1) + (one != 0); }
int two(int k) { int r = 0; { static int c; c += k; r += c; } { static int c; c += 10 * k; r += c; } return r; }
int two_init(int k) { int r = 0; { static int c = 1; c += k; r += c; } { static int c = 100; c += 10 * k; r += c; } return r; }
int call_big(cvullp_t p) { return big(p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p); }
int (*(*ret(int (*(*q)[3])(char)))(long))[2] { return 0; }
"""


@pytest.mark.parametrize("level", ["0", "1", "2", "s"])
def test_declarations_load(tmp_path, level):
    src = tmp_path / "d.c"
    # two struct tags that differ only past the 256th character
    tag = "s" * 260
    src.write_text(DECLS + f"struct {tag}1 {{ int a; }};\nstruct {tag}2 {{ int a, b; }};\n"
                   f"int tags(struct {tag}1 *p, struct {tag}2 *q) {{ return p->a + q->b; }}\n")
    r = subprocess.run([sys.executable, str(ROOT / "scripts" / "tir_roundtrip.py"), "-O", level, "--list", str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0 and "rejected" not in r.stdout and "unwritten" not in r.stdout, r.stdout + r.stderr
    r = compile_(src, tmp_path, "-O" + level, TCC_IR_SAVE=str(tmp_path / "out"))
    assert r.returncode == 0, r.stderr
    # two block-scope statics named `c` stay two objects
    two = (tmp_path / "out" / "two.c").read_text()
    assert "static int c;" in two and "static int __tir_static" in two, two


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


# `&f` folded into the AND as a bare slot of the caller's argument area: its address, not the word in it
STACK_ARG_ADDRESS = """\
__attribute__((tcc_ir)) int g(int a, int b, int c, int d, int e, int f)
{
  .counts 3, 0, 6;
  .ir leaf=1 argregbytes=16 argstackbytes=8 maxorig=3;
  .iv P0 r0=255 r1=255;
  .iv P1 r0=255 r1=255;
  .iv P2 r0=255 r1=255;
  .iv P3 r0=255 r1=255;
  .iv P4 stack=1 r0=255 r1=255;
  .iv P5 addr=1 stack=1 off=4 r0=63 aoff=4;
  .pform 0, 1, 0, P0, 0, 0, 0, 0;
  .pform 1, 1, 0, P1, 0, 0, 0, 0;
  .pform 2, 1, 0, P2, 0, 0, 0, 0;
  .pform 3, 1, 0, P3, 0, 0, 0, 0;
  .pform 4, 2, 0, P4, 0, 0, 0, 0;
  .pform 5, 2, 0, P5, 4, 0, 0, 0;
  0: AND T1:u32, stack(4):u32!p, imm(-16):u32;
  1: ADD T2:i32, T1:i32, *stack(0, P4):i32!p!nv!a4;
  2: RETURNVALUE T2:i32;
}
"""


@pytest.mark.parametrize("level", ["-O0", "-O2"])
def test_stack_argument_address_is_not_loaded(tmp_path, level):
    src = tmp_path / "a.c"
    src.write_text(STACK_ARG_ADDRESS)
    r = compile_(src, tmp_path, level)
    assert r.returncode == 0, r.stderr
    dis = subprocess.run(["arm-none-eabi-objdump", "-d", str(tmp_path / "a.o")], capture_output=True, text=True).stdout
    assert len(re.findall(r"\bldr", dis)) == 1 and re.search(r"\badd(\.w|w)?\s+\w+, sp, #", dis), dis
