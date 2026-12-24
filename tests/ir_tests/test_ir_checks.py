"""The IR interpreter and verifier (docs/ir_checks.md), and the corpus run over this directory.

- a pass that is broken on purpose (TCC_IR_BREAK) must be named, at every level it runs;
- clean code gives no report;
- scripts/ir_check.py over tests/ir_tests/*.c finds nothing that tests/formal/ir_check_known.txt does not explain;
- -Wlifetime agrees with the exact oracle on a sample of tests/formal/lifetime_core.py, every shape;
- docs/review: cards are well formed (a stale card is work to do, not a failure)."""

import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent.parent
TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SRC = """\
extern int sink(int);
int sum(const int *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s = s + p[i];
  return s;
}
int calls(int x) { if (x > 3) return sink(x + 7); return x; }
struct S { short a; unsigned char b; int c; };
void mem(struct S *s, int k) { s->c = k + s->a; s->b = (unsigned char)s->c; }
long long wide(long long a, int b) { return a * b + (a >> 3); }
float fl(float a, float b) { return a > b ? a + b : a * b; }
"""


def check(tmp_path, *flags, **env):
    src = tmp_path / "t.c"
    src.write_text(SRC)
    r = subprocess.run([str(TCC), "-ccompat", "-w", *flags, "-c", str(src), "-o", str(tmp_path / "t.o")],
                       env=dict(os.environ, TCC_IR_EXEC="60", TCC_IR_VERIFY="1", **env), capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return [line for line in r.stderr.splitlines() if ": after " in line]


@pytest.fixture(scope="module", autouse=True)
def built_in(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("probe")
    (tmp / "p.c").write_text("int f(int a) { return a; }\n")
    r = subprocess.run([str(TCC), "-ccompat", "-w", "-O1", "-c", str(tmp / "p.c"), "-o", str(tmp / "p.o")],
                       env=dict(os.environ, TCC_IR_EXEC="4", TCC_IR_EXEC_VERBOSE="1"), capture_output=True, text=True)
    if "irexec" not in r.stderr:
        pytest.skip("compiled without CONFIG_debugenv")


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
def test_clean(tmp_path, level):
    assert check(tmp_path, level) == []


@pytest.mark.parametrize("level", ["-O1", "-O2", "-Os"])
@pytest.mark.parametrize("broken", ["compact_temps", "sra", "ssa:dce"])
def test_interpreter_names_the_pass(tmp_path, level, broken):
    got = check(tmp_path, level, TCC_IR_BREAK=broken)
    assert got and all(f"after {broken}:" in line and line.startswith("irexec:") for line in got), got


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
def test_two_values_in_one_register(tmp_path, level):
    got = check(tmp_path, level, TCC_IR_BREAK="regalloc")
    assert got and all("after regalloc:" in line for line in got), got
    assert check(tmp_path, level, TCC_IR_BREAK="regalloc", TCC_IR_EXEC_REGS="0") == []


@pytest.mark.parametrize("level", ["-O1", "-O2"])
def test_verifier_names_the_pass(tmp_path, level):
    got = check(tmp_path, level, TCC_IR_BREAK="compact_temps,jump")
    assert any("after compact_temps: V1" in line for line in got), got


def interpret(tmp_path, src, *flags, **env):
    (tmp_path / "t.c").write_text(src + "\n")
    r = subprocess.run([str(TCC), "-ccompat", "-w", *flags, "-c", str(tmp_path / "t.c"), "-o", str(tmp_path / "t.o")],
                       env=dict(os.environ, **env), capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return r.stderr


# An unknown call may return a pointer to the frame that it was given, and not one it was not given.
@pytest.mark.parametrize("src,text,seen", [
    ("int *keep(int *); int f(void) { int a[2]; a[0] = 1; if (keep(a) == a) return 0x4d2; return 1; }", ": 0x4d2\n", True),
    ("int *keep(long long *); int f(void) { long long a[2]; a[0] = 1; if (keep(a) == (int *)a) return 0x4d2; return 1; }",
     ": 0x4d2\n", False),
    ("int *keep(int *); int f(void) { int *p; { int b[2]; b[0] = 5; p = keep(b); } { int c[2]; c[0] = 6; keep(c); } return *p; }",
     "block is over", True),
    ("int *keep(int *); int f(void) { int b = 5; if (keep(&b) == &b) return 0x4d2; return 1; }", ": 0x4d2\n", True),
    ("int *keep(int *); int f(int b) { if (keep(&b) == &b) return 0x4d2; return 1; }", ": 0x4d2\n", True),
    ("int *keep(int *); int f(void) { int *p; { int b = 5; p = keep(&b); } { int c = 6; keep(&c); } return *p; }",
     "block is over", True),
    ("int *keep(int *); int f(void) { int s = 0; for (int i = 0; i < 3; i++) { int b = i; int *p = keep(&b); s = *p + b; } return s; }",
     "block is over", False),
    # an inlined body's and a statement expression's variables end with it
    ("int *keep(int *); static inline __attribute__((always_inline)) int g(int x) { int b = x; return keep(&b) == &b; }"
     " int f(int x) { if (g(x)) return 0x4d2; return 1; }", ": 0x4d2\n", True),
    ("int *keep(int *); static inline __attribute__((always_inline)) int *g(int x) { int b = x; return keep(&b); }"
     " int f(int x) { return *g(x); }", "block is over", True),
    ("int *keep(int *); static inline __attribute__((always_inline)) int g(int x) { int b = x; int *p = keep(&b); return *p + b; }"
     " int f(int x) { int s = 0; while (x-- > 0 && s < 9) s += g(x); return s; }", "block is over", False),
    ("int *keep(int *); int f(int x) { return ({ int b = x; keep(&b) == &b ? 0x4d2 : 1; }); }", ": 0x4d2\n", True),
    ("int *keep(int *); int f(int x) { int *p = ({ int b = x; keep(&b); }); return *p; }", "block is over", True),
    ("int *keep(int *); int f(int x) { return ({ int b = x; keep(&b); b; }) + 1; }", "block is over", False),
])
def test_returned_frame_pointer(tmp_path, src, text, seen):
    runs = [interpret(tmp_path, src, "-O1", TCC_IR_EXEC="24", TCC_IR_EXEC_TRACE=str(k)) for k in range(24)]
    assert not [r for r in runs if ": after " in r]
    assert any(text in r for r in runs) == seen


# f(*p, g()) is not usable, f(x, g()) is: no call changes a variable whose address nobody takes.
def test_argument_read_around_a_call(tmp_path):
    none = "f: 0 of 30 inputs usable"
    src = "int g(void); int h(int, int); int f(int %s) { %s return h(%s, g()); }"
    assert none not in interpret(tmp_path, src % ("x", "int v = x * 3u;", "v"), "-O1", TCC_IR_EXEC="30", TCC_IR_EXEC_VERBOSE="1")
    assert none in interpret(tmp_path, src % ("*p", "", "*p"), "-O1", TCC_IR_EXEC="30", TCC_IR_EXEC_VERBOSE="1")


# The result of a pure call goes with the frame objects it was given: other bytes, another result.
@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
def test_pure_call_reads_the_frame(tmp_path, level):
    src = """__attribute__((pure)) int sum(const int *);
int f(int x) { int a[2]; a[0] = x; a[1] = 1; int s = sum(a); a[0] = x ^ %d; return s == sum(a) ? 0x4d2 : 1; }
struct S { const int *p; int n; }; __attribute__((pure)) int by_value(struct S);
int g(int x) { int a[2]; a[0] = x; a[1] = 1; struct S s = {a, 2}; return by_value(s) + sum(a) + sum(a); }
"""
    runs = [[interpret(tmp_path, src % k, level, TCC_IR_EXEC="24", TCC_IR_EXEC_FUNC="f", TCC_IR_EXEC_TRACE=str(i)) for i in range(24)]
            for k in (0, 1)]
    assert all(": 0x4d2\n" in r for r in runs[0])
    assert not all(": 0x4d2\n" in r for r in runs[1])
    assert ": after " not in interpret(tmp_path, src % 1, level, TCC_IR_EXEC="60")


# All of an object, and all the pointers of a call, not the first few.
@pytest.mark.parametrize("decl,call", [("const int *", "a + 0"), ("int, " + "const int *, " * 5 + "const int *", "1, b, b, b, b, b, a"),
                                       ("const int *", "a + 35")])
def test_pure_call_sees_all(tmp_path, decl, call):
    src = """__attribute__((pure)) int sum(%s); void fill(int *);
int f(void) { int a[40], b[2]; fill(a); fill(b); a[30] = 1; int s = sum(%s); a[30] = 2; return s == sum(%s) ? 0x4d2 : 1; }
""" % (decl, call, call)
    runs = [interpret(tmp_path, src, "-O1", TCC_IR_EXEC="24", TCC_IR_EXEC_TRACE=str(i)) for i in range(24)]
    assert not all(": 0x4d2\n" in r for r in runs)
    assert not [r for r in runs if ": after " in r]


def test_callee_fills_a_large_object(tmp_path):
    src = "void fill(int *); int f(void) { int a[9000]; fill(a + 20); return a[8999] ^ a[3]; }"
    assert "f: 30 of 30 inputs usable" in interpret(tmp_path, src, "-O1", TCC_IR_EXEC="30", TCC_IR_EXEC_VERBOSE="1")


def test_large_object_is_new_in_each_round(tmp_path):
    src = "void fill(int *); int f(int x) { int s = 0; for (int i = 0; i < 2; i++) { int a[2000]; if (!i) fill(a); s += a[1900]; } return s; }"
    assert "f: 0 of 30 inputs usable" in interpret(tmp_path, src, "-O1", TCC_IR_EXEC="30", TCC_IR_EXEC_VERBOSE="1")


# An inlined body's variables are unwritten each time it runs: a result it did not return is not the last round's.
def test_inlined_body_starts_unwritten(tmp_path):
    src = """int b; signed char c; int bar(int);
int foo(int e) { if (e >= 'a') return e; }
void baz(void) { while (c < 1) ; for (; bar(c - 1); b = foo(c)) ; }
"""
    assert ": after " not in interpret(tmp_path, src, "-Os", TCC_IR_EXEC="250")


# A number that the program computes is not an address of the frame: the store of a word is the store of its byte.
def test_number_like_a_frame_address(tmp_path):
    src = "struct S { unsigned a, b, i : 16, j : 8, k : 8; } d; void f(unsigned x) { d.j &= x; }"
    assert ": after " not in interpret(tmp_path, src, "-O2", TCC_IR_EXEC="250")


# Corpus programs that only `make full-test` ran, in the everyday run too:
# leaving SSA moved a loop update between a PARAM and its CALL, the
# interpreter overwrote the argument of a callee that only reads it, and
# (the last two) a load put in front of its reader or hoisted out of a loop
# had the orig_index of another instruction.
@pytest.mark.parametrize("name", ["1183_deferred_param_loop_phi_coalesce", "1177_csf_changed_mask_read_width",
                                  "367_ssa_addr_cse_hoist", "930_vectorize_shapes"])
def test_every_pass_agrees(name):
    r = subprocess.run([sys.executable, str(ROOT / "scripts/ir_check.py"), "-O", "1,2,s", "-n", "15", "-j", "1",
                        str(ROOT / "tests/ir_tests" / (name + ".c"))], capture_output=True, text=True, cwd=ROOT)
    assert r.returncode == 0, r.stdout[-6000:] + r.stderr[-2000:]


# Arrays whose first elements nothing names: the frame was cut at the lowest named one, below sp the rest went
# (newlib's cephes __emulm, found by the interpreter after regalloc).
UNNAMED_START = r"""
typedef unsigned short U;
void addm(const U *x, U *y)
{
  for (int i = 2; i < 9; i++) {
    *y = (U)(*x + 1);
    --x;
    --y;
  }
}
static void m16m(U a, U *b, U *c)
{
  U *pp, *ps, p[9];
  unsigned long aa = a, m, carry;
  int i;
  pp = &p[7];
  *pp++ = 0;
  *pp = 0;
  ps = &b[8];
  for (i = 3; i < 9; i++) {
    if (*ps == 0) --ps;
    m = aa * *ps--;
    carry = (m & 0xffff) + *pp;
    *pp-- = (U)carry;
    carry = (carry >> 16) + (m >> 16) + *pp;
    *(pp - 1) = carry >> 16;
  }
  for (i = 2; i < 9; i++) c[i] = p[i];
}
int emulm(const U *a, U *b)
{
  const U *p = &a[8];
  U *q, pprod[9], equot[9], j = 0;
  q = &equot[8];
  for (int i = 3; i < 9; i++) {
    m16m(*p--, b, pprod);
    addm(pprod + 8, equot + 8);
    j |= *q;
  }
  return j;
}
"""


def test_array_whose_start_is_not_named(tmp_path):
    err = interpret(tmp_path, UNNAMED_START, "-O2", TCC_IR_EXEC="15")
    assert "irexec" not in err, err


# umaal_fusion moves the high half's shift and puts the PACK64 in its place.
def test_umaal_pack_has_its_own_orig_index(tmp_path):
    err = interpret(tmp_path, "typedef unsigned long long L; typedef unsigned U;\n"
                    "L hi(L a, L b, L *lo) { L p0 = (L)(U)a * (U)b, p1 = (L)(U)(a >> 32) * (U)b, p2 = (L)(U)a * (U)(b >> 32),"
                    " p3 = (a >> 32) * (b >> 32); L m = p1 + (p0 >> 32); L n = p2 + (U)m; *lo = n << 32 | (U)p0;"
                    " return p3 + (m >> 32) + (n >> 32); }", "-O2", TCC_IR_VERIFY="1")
    assert "V8" not in err, err


# --b of a _Bool in memory read the flags for the store and again for the value: const_prop_tmp folded the first read and
# dropped the compare, and the second took whatever flags the caller left.
@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2"])
def test_predecrement_of_a_bool_reads_the_flags_once(tmp_path, level):
    err = interpret(tmp_path, "int f(void) { _Bool b[1] = {1}; b[0] = 0; int r = --b[0]; return r * 10 + b[0]; }"
                    " int g(_Bool *p) { return --*p + ++p[1]; }", level, TCC_IR_VERIFY="1")
    assert "V9" not in err, err


# `make full-test` only (TCC_TEST_FULL=1): the passes are checked on every
# compile there.  One test per shard of the compiles, one compile at a time: xdist spreads the
# shards over its workers.  As a single test running four compiles at once this
# was a minute-long tail that every other worker had finished long before.
CORPUS_SHARDS = 32


@pytest.mark.full
@pytest.mark.heavy
@pytest.mark.parametrize("shard", range(CORPUS_SHARDS))
def test_corpus(shard):
    r = subprocess.run([sys.executable, str(ROOT / "scripts/ir_check.py"), "-O", "1,2,s", "-n", "15", "-j", "1",
                        "--shard", "%d/%d" % (shard, CORPUS_SHARDS), str(ROOT / "tests/ir_tests")],
                       capture_output=True, text=True, cwd=ROOT)
    assert r.returncode == 0, r.stdout[-6000:] + r.stderr[-2000:]


@pytest.mark.parametrize("level", ["-O0", "-O2"])
def test_lifetime_oracle(level):
    r = subprocess.run([sys.executable, str(ROOT / "tests/formal/lifetime_core.py"), "--shape", "all", "--every", "41",
                        level], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout[-6000:] + r.stderr[-2000:]


@pytest.mark.parametrize("level", ["-O0", "-O2"])
def test_borrow_oracle(level):
    r = subprocess.run([sys.executable, str(ROOT / "tests/formal/borrow_core.py"), "--every", "23", level],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stdout[-6000:] + r.stderr[-2000:]


@pytest.mark.skipif(not shutil.which("ctags"), reason="needs universal-ctags")
def test_review_cards():
    r = subprocess.run([sys.executable, str(ROOT / "scripts/review_list.py"), "--check"], capture_output=True, text=True)
    bad = [line for line in r.stdout.splitlines() if "stale" not in line and "every card fits" not in line]
    assert not bad and not r.stderr, r.stdout + r.stderr


# Signed overflow of a long long is UB as of an int: cmp_offset_fold may take x + 7 > x - 7 as true, so an input near
# INT64_MAX must stop the run, not blame the pass (2026-12-11, batch 24 cmp_offset_fold co_resolve_base d1/e1).
def test_llong_signed_overflow_is_ub(tmp_path):
    src = "int f(long long x) { long long y = x + 7, z = x - 7; return (y > z) + 2 * (y != z) + 4 * (y < z); }"
    assert ": after " not in interpret(tmp_path, src, "-O1", TCC_IR_EXEC="250")
