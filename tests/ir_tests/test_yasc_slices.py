"""yasc slices (source/frontend/gen/expr/yasc_slices.c, docs/yasc/slices.md).

yasc_slice_cases.c takes the case to run as argv[1]: it reaches its "ok" line
with the value, or traps on a slice's check (`udf #254`, a HardFault on the
QEMU board).  The checks are on at every -O; the optimizer drops the ones it
proves, which the codegen tests below pin.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

from qemu_run import ASAN_ENABLED, CompileConfig, build_qemu_command, compile_testcase

CURRENT_DIR = Path(__file__).parent
ROOT = CURRENT_DIR.parent.parent
TCC = ROOT / "armv8m-tcc"
MACHINE = "mps2-an505"
LEVELS = ["-O0", "-O1", "-O2", "-Os"]

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

RUNS = {
    "sum": 15,
    "sum_down": 15,
    "sum_post_dec": 5470,   # 5, 4, 3, 2, 1 in base 3, then an empty one
    "down_stops": 14,       # 5 + 4 + 3 + 2, stopped at 0
    "at": 5,
    "st_lens": 333012,     # static slices: 3, 3, "abc", none, one zero int, 2 words
    "st_index": 664,
    "st_words": 5831,       # every character of every table, through a struct
    "st_local": 651,
    "st_write": 304,
    "zero_int": 1,          # const int[1] = {0}: one element, not the string ""
    "part": 93,             # sum(2, 3, 4) * 10 + len 3
    "part_empty": 0,
    "tail": 9,              # 4 + 5
    "array_slice": 90305,   # 2 + 3, (1 + 2) * 100, (4 + 5) * 10000
    "pointer_slice": 9,     # 2 + 3 + 4
    "fill": 10112021,      # 10, 11, then 20, 21 from [2:]
    "string": 31,           # len 3, then its zero
    "string_tail": 31,      # "llo": len 3, zero-terminated still
    "nested": 235,          # 2 rows, the second of len 3, its [2] is 5
    "vla": 94,              # 2 + 3 + 4, len 4
    "sentinel_read": 32,    # s[len] == 0; walk to the zero: 3, from [1:]: 2
    "sentinel_cut": 371,    # strlen 3 after the cut, len still 7, buf[1] 'x'
    "terminated_pointer": 22,
    "terminated_array": 20,
}
TRAPS = ["at_len", "st_past", "at_neg", "down_wraps", "part_past_end", "part_backwards", "tail_past_end", "store_past_end",
         "sentinel_past", "sentinel_overwrite", "sentinel_overwrite_const", "sentinel_bump",
         "terminated_no_zero", "terminated_past_array", "terminated_past_slice", "strnlen_then_write",
         "strlen_then_write"]


def _build(tmp_path, opt):
    cfg = CompileConfig(extra_cflags=opt, output_dir=tmp_path / "build", output_suffix=opt.strip("-"))
    res = compile_testcase([CURRENT_DIR / "yasc_slice_cases.c"], MACHINE, config=cfg)
    assert res.success, res.error
    return res.elf_file


def _run(elf, case):
    proc = subprocess.run(build_qemu_command(MACHINE, elf, [case]), shell=True, capture_output=True, text=True,
                          timeout=60)
    out = proc.stdout + proc.stderr
    assert f"go {case}" in out, out
    if "HardFault" in out:
        assert re.search(r"CFSR=0x00010000", out), out  # UNDEFINSTR: the check's udf
        return "trap"
    m = re.search(rf"(?m)^ok {case} (-?\d+)", out)
    assert m, out
    return int(m.group(1))


@pytest.mark.heavy
@pytest.mark.parametrize("opt", LEVELS)
def test_slice_cases(tmp_path, opt):
    elf = _build(tmp_path, opt)
    got = {c: _run(elf, c) for c in list(RUNS) + TRAPS}
    assert {c: got[c] for c in RUNS} == RUNS
    assert {c for c in TRAPS if got[c] != "trap"} == set()


def _compile(tmp_path, body, opt="-O1", name="t"):
    src = tmp_path / f"{name}.c"
    src.write_text("#pragma yasc\n" + body)
    obj = tmp_path / f"{name}.o"
    proc = subprocess.run([str(TCC), "-c", opt, str(src), "-o", str(obj)], capture_output=True, text=True)
    return proc, obj


ERRORS = {
    "arith": ("int f([]int s) { return s + 1; }", "a slice is used by"),
    "compare": ("int f([]int s) { return s == s; }", "a slice is used by"),
    "from_pointer": ("void f(int *p) { []int s = p; (void)s; }", "slice it, p[0:n]"),
    "to_pointer": ("void f([]int s) { int *view p = s; (void)p; }", "use .ptr and .len"),
    "member": ("int f([]int s) { return s.size; }", "a slice has .ptr and .len, not .size"),
    "len_store": ("void f([]int s) { s.len = 3; }", ""),
    "drop_const": ("void f([]const int s) { []int t = s; (void)t; }", "does not convert"),
    "sentinel_array": ("void f(void) { char b[4]; [:0]char s = b; (void)s; }", "only a string literal"),
    "pointer_no_end": ("void f(int *p) { []int s = p[1:]; (void)s; }", "a pointer has no length"),
    "vla": ("void f(int n) { int v[n]; []int s = v; (void)s; }", "slice the VLA with its length"),
    "cast": ("void f(unsigned long long x) { []int s = ([]int)x; (void)s; }", "a cast to a slice"),
    "terminated_not_zero": ("void f(char *p) { [:0]char s = p[0:2:1]; (void)s; }", "x[a:b:0]"),
    "terminated_pointers": ("void f(int *view *p) { (void)p[0:2:0]; }", "holds integers"),
    "terminated_drops": ("void f([]char s) { [:0]char t = s; (void)t; }", "does not convert"),
}


@pytest.mark.parametrize("case", sorted(ERRORS))
def test_misuse_is_an_error(tmp_path, case):
    body, msg = ERRORS[case]
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode != 0, f"{case} compiled"
    assert msg in proc.stderr, proc.stderr


def test_conversions_that_compile(tmp_path):
    proc, _ = _compile(tmp_path, """
static int nums[4];
void use([]const int s);
void f([]int s, [:0]const char z)
{
  []const int t = s;          /* adds const */
  []const char w = z;         /* drops the sentinel */
  [:0]const char lit = "x";   /* a literal ends in a zero */
  [][]const int rows = (([]const int[2]){t, nums[1:3]});
  use(nums);                  /* an array argument */
  use(t[1:]);
  (void)w; (void)lit; (void)rows;
}
""")
    assert proc.returncode == 0, proc.stderr


def test_storage_class_before_a_slice(tmp_path):
    """the storage class written before `[]` is the declaration's: a typedef
    names the slice type, static is local, extern defines nothing"""
    proc, obj = _compile(tmp_path, """
typedef []const int Ints;
typedef [:0]const char Word;
typedef []const Word Words;
int sum(Ints s);
int sum([]const int s) { int t = 0; for (unsigned i = 0; i < s.len; i++) t += s[i]; return t; }
static Word kw[] = {"if", "else"};
static []const int none;
extern []const int elsewhere;
unsigned all(Words w) { return w[0].len; }
int f(void)
{
  Ints none_here = none;
  static []const int kept;
  Word w = "ab";
  struct { Word w; Ints i; } m = {w, kept};
  return sum(none_here) + sum(elsewhere) + sum(m.i) + (m.w.len == 2) + (all(kw) == 2) + (sizeof(Word) == 8);
}
""")
    assert proc.returncode == 0, proc.stderr
    syms = subprocess.run(["arm-none-eabi-nm", str(obj)], capture_output=True, text=True).stdout
    kinds = {l.split()[-1]: l.split()[-2] for l in syms.splitlines()}
    assert kinds["elsewhere"] == "U", syms
    assert kinds["kw"].islower() and kinds.get("none", "b").islower(), syms  # local
    assert not {"Ints", "Word", "Words"} & set(kinds), syms


CONST_STORES = {
    "global": "static const int a[3] = {1, 2, 3}; static const []const int b = a; void f(void) { b = a; }",
    "table": 'static const [:0]const char kw[] = {"if", "else"}; void f(void) { kw[0] = "x"; }',
    "local": "void f([]int s) { const []int c = s; c = s; }",
    "second": "void f([]int s) { const []int c = s, d = s; (void)c; d = s; }",
    "member": "struct m { const []int w; }; void f(inout struct m *m, []int t) { m->w = t; }",
    "inner": "void f([]const []int s, []int t) { s[0] = t; }",
    "drop": "static const []const int rows[2]; void f(void) { [][]const int r = rows; (void)r; }",
}


@pytest.mark.parametrize("case", sorted(CONST_STORES))
def test_const_before_a_slice_is_the_slice_s(tmp_path, case):
    proc, _ = _compile(tmp_path, CONST_STORES[case])
    assert proc.returncode != 0, f"{case} compiled"
    # ("lvalue expected": a static const with a known value, as for an int)
    assert re.search("read-only|lvalue expected|does not convert", proc.stderr), proc.stderr


@pytest.mark.parametrize("opt", LEVELS)
def test_const_slices_compile(tmp_path, opt):
    """every use of a const slice; the elements stay writable; what the const value is copied into is not const"""
    proc, obj = _compile(tmp_path, """
static const [:0]const char kw[] = {"if", "else"};
extern const []const [:0]const char tables;
unsigned sum([]const int s);
unsigned f(const []int s, unsigned i)
{
  const []int c = s;
  []int d = c;
  const []const int e = c[1:];
  const struct { []int m; } st = {c};
  c[0] = 1;
  c[1:][0] = 2;
  d = c;
  auto g = c;
  g = d;
  const []const [:0]const char all = kw;
  volatile []int v = s;
  v = d;
  return sum(c) + sum(e) + sum(g) + sum(st.m) + v.len + all[i].len + kw[i].len + tables.len;
}
""", opt)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("share,sec", [("-share-rodata", "d"), ("-no-share-rodata", "r")])
def test_const_static_slices_are_where_they_can_be_relocated(tmp_path, share, sec):
    """a const slice holds an address: .rodata, but .data when that is shared"""
    src = tmp_path / "t.c"
    src.write_text("""#pragma yasc
static const [:0]const char kw[] = {"if", "else"};
static const struct { int t; []const [:0]const char w; } st = {1, kw};
static const int three[3] = {1, 2, 3};
unsigned f(unsigned i);
unsigned f(unsigned i) { return kw[i].len + st.w[i].len + (three[i] == 2); }
""")
    obj = tmp_path / "t.o"
    proc = subprocess.run([str(TCC), "-c", "-O1", "-w", share, str(src), "-o", str(obj)], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    syms = subprocess.run(["arm-none-eabi-nm", str(obj)], capture_output=True, text=True).stdout
    for name, want in (("kw", sec), ("st", sec), ("three", "r")):
        assert re.search(rf" {want} {name}$", syms, re.M), syms


LITERALS = """
static const [:0]const char unused[] = {"x", "yy"};   /* parsed without its data */
static const []const [:0]const char unused_lists[] = {unused};
unsigned use([:0]const char s);
unsigned f(void);
unsigned f(void) { if (0) use("dead"); return use("owned") + use("a" "b"); }
static inline unsigned never(void) { return use("never called"); }
"""


@pytest.mark.parametrize("flags", [["-O0"], ["-O2"], ["-Os"], ["-fsyntax-only"], ["-O2", "-fsyntax-only"]])
def test_a_literal_is_one_where_no_data_is_written(tmp_path, flags):
    """an unused static, dead code, an inline never called, -fsyntax-only: the
    literal's bytes are in no section, it is a string all the same"""
    src = tmp_path / "t.c"
    src.write_text("#pragma yasc\n" + LITERALS)
    proc = subprocess.run([str(TCC), *flags, "-c", str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    src.write_text("#pragma yasc\nunsigned use([:0]const char s); static const char b[2] = {'a', 'b'};\n"
                   "unsigned f(void) { return use(b); }\n")
    proc = subprocess.run([str(TCC), *flags, "-c", str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    assert proc.returncode != 0 and "only a string literal" in proc.stderr, proc.stderr


def test_static_slice_of_what_is_not_constant(tmp_path):
    for init in ["q", "a[0:v()]", "v() ? a : a"]:
        proc, _ = _compile(tmp_path, "int v(void); static const int a[3] = {1, 2, 3}; extern []const int q;\n"
                           f"static []const int s = {init}; unsigned f(void) {{ return s.len; }}\n")
        assert proc.returncode != 0 and ("constant" in proc.stderr or "cannot be made now" in proc.stderr), \
            init + proc.stderr


def test_slice_parameter_is_a_view_source(tmp_path):
    """a view result may point into a slice parameter (the elision, borrows(s))"""
    proc, _ = _compile(tmp_path, """
const int *view first([]const int s) { return s.ptr; }
const int *borrows(s) at([]const int s, int *q, unsigned i) { (void)q; return &s[i]; }
""")
    assert proc.returncode == 0, proc.stderr


def _disasm(obj):
    return subprocess.run(["arm-none-eabi-objdump", "-d", str(obj)], capture_output=True, text=True).stdout


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_checks_the_loop_proves_cost_nothing(tmp_path, opt):
    """s[i] for i < s.len, up or down, and constant indexes into a slice of an
    array: no check left; a slice is r0:r1"""
    proc, obj = _compile(tmp_path, """
int sum([]const int s) { int t = 0; for (unsigned i = 0; i < s.len; i++) t += s[i]; return t; }
int down([]const int s) { int t = 0; for (unsigned i = s.len; i > 0; i--) t += s[i - 1]; return t; }
unsigned len([]const char s) { return s.len; }
""", opt)
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    assert "udf" not in dis, dis
    body = dis.split("<len>:")[1]
    assert re.search(r"\tmov\s+r0, r1\b|\tmovs?\s+r0, r1\b", body) or "r1" in body.split("bx")[0], body


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_second_access_to_a_proven_element_costs_nothing(tmp_path, opt):
    """i < w.len holds for every w[i] of the body, the ones after a branch or a
    call too (a word table's lookup: lengths first, then the characters)"""
    proc, obj = _compile(tmp_path, """
int use(int a);
int cmp([:0]const char a);
int both([]const int w, int n)
{ for (unsigned i = 0; i < w.len; ++i) if (w[i] == n && use(w[i])) return 1; return 0; }
int row([]const int w)
{ int r = 0; for (unsigned i = 0; i < w.len; ++i) { r += use(w[i]); r += use(w[i]); } return r; }
int word([]const [:0]const char w, unsigned n)
{ for (unsigned i = 0; i < w.len; ++i) if (w[i].len == n && cmp(w[i])) return 1; return 0; }
""", opt)
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    assert "udf" not in dis, dis


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_post_decrement_loop_proves_its_index(tmp_path, opt):
    """`i = len; i-- > 0`: the body sees w - 1 of a w above 0, at most len"""
    proc, obj = _compile(tmp_path, """
int use(int a);
int sum([]const int s) { int r = 0; for (unsigned i = s.len; i-- > 0;) r += s[i]; return r; }
int twice([]const int s) { int r = 0; for (unsigned i = s.len; i-- > 0;) if (s[i] && use(s[i])) r += s[i]; return r; }
int ne([]const int s) { int r = 0; unsigned i = s.len; while (i-- != 0) r += use(s[i]); return r; }
""", opt)
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    assert "udf" not in dis, dis


DOWN_KEPT = {
    # a fact about this trip's i says nothing about the trip that wrapped
    "untested_back_edge": "int f([]const int s) { int r = 0; unsigned i = s.len; if (i == 0) return 0; for (;;) { i--; if (i > 0) r += use(s[i]); if (!use(r)) break; } return r; }",
    "untested_back_edge_ne": "int f([]const int s) { int r = 0; unsigned i = s.len; if (i == 0) return 0; for (;;) { i--; if (i != 0) r += use(s[i]); if (!use(r)) break; } return r; }",
    "untested_back_edge_gt": "int f([]const int s) { int r = 0; unsigned i = s.len; if (i == 0) return 0; for (;;) { i--; if (i > 5) r += use(s[i]); if (!use(r)) break; } return r; }",
    "untested_entry": "int f([]const int s) { int r = 0; unsigned i = s.len; do { i--; r += use(s[i]); } while (i > 0); return r; }",
    "other_start": "int f([]const int s, unsigned n) { int r = 0; for (unsigned i = n; i-- > 0;) r += use(s[i]); return r; }",
    "wraps": "int f([]const int s, unsigned n) { int r = 0; for (unsigned i = s.len; i-- != n;) r += use(s[i]); return r; }",
    "step_two": "int f([]const int s) { int r = 0; for (unsigned i = s.len; i > 0;) { i -= 2; r += use(s[i]); } return r; }",
    "old_value": "int f([]const int s) { int r = 0; for (unsigned i = s.len; i > 0; i--) r += use(s[i]); return r; }",
    # k == i here only; the back edge's k > 0 says nothing about i in another trip
    "equal_in_scope": "int f([]const int s, unsigned k) { int r = 0; unsigned i = s.len; if (i == 0) return 0; for (;;) { i--; if (i == 0xffffffffu && k == 0xffffffffu) r += use(s[i]); if (k == 0) break; if (r > 99) break; } return r; }",
    "stepped_up": "int f([]const int s) { int r = 0; for (unsigned i = s.len; i-- > 0;) { if (use(1)) i += 2; r += use(s[i]); } return r; }",
}


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
@pytest.mark.parametrize("case", sorted(DOWN_KEPT))
def test_downward_loops_keep_what_is_not_proven(tmp_path, case, opt):
    proc, obj = _compile(tmp_path, "int use(int a);\n" + DOWN_KEPT[case], opt, name=case)
    assert proc.returncode == 0, proc.stderr
    assert "udf" in _disasm(obj)


# `*&v`: v stays in memory, a VAR with stores (ssa:vrp's sv_write_is_current)
STORED_KEPT = {
    "store_last": "{ unsigned y = p[k], o = v; if (y < 10) r += s[o]; *&v = y; }",
    "read_in_an_arm": "{ unsigned o = 0; if (get(0)) o = v; unsigned y = p[k]; if (y < 10) r += s[o]; *&v = y; }",
    "skipped_write": "{ unsigned y = p[k]; if (get(0)) *&v = y; unsigned o = v; if (y < 10) r += s[o]; }",
}


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
@pytest.mark.parametrize("case", sorted(STORED_KEPT))
def test_stored_index_of_another_trip_is_checked(tmp_path, case, opt):
    proc, obj = _compile(tmp_path, "extern const unsigned tab[10];\nunsigned get(unsigned k);\nunsigned f(unsigned n, const unsigned p[n]);\n"
                         "unsigned f(unsigned n, const unsigned p[n]) { []const unsigned s = tab; unsigned v, r = 0; *&v = 0;\n"
                         "for (unsigned k = 0; k < n; k++) " + STORED_KEPT[case] + " return r; }\n", opt, name=case)
    assert proc.returncode == 0, proc.stderr
    assert "udf" in _disasm(obj)


# A yasc word glued to its '*' or '?' wherever the input buffer ends
GLUED = {"maybe_owned": "char *?owned a", "owned": "char *owned a", "group": "char *@(const, owned) a",
         "handle": "int ?owned(close) a"}


@pytest.mark.parametrize("case", sorted(GLUED))
def test_pointer_words_across_the_input_buffer_end(tmp_path, case):
    decl = "int close(int drop ?owned(close) fd);\nvoid f(void);\n"
    line = "extern void g(" + GLUED[case] + ");\n"
    for at in range(8192 - 12 - len(line), 8192 + 4):
        src = tmp_path / "t.c"
        pad = at - len("#pragma yasc\n" + decl) - 5
        src.write_text("#pragma yasc\n" + decl + "/*" + "x" * pad + "*/\n" + line)
        r = subprocess.run([str(TCC), "-c", str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
        assert r.returncode == 0, (at, r.stderr)


def test_unproven_index_keeps_one_compare(tmp_path):
    proc, obj = _compile(tmp_path, "int at([]const int s, unsigned i) { return s[i]; }\n", "-O2")
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    assert dis.count("udf") == 1, dis


def test_sentinel_costs(tmp_path):
    """[:0]: a zero stored at an index up to len is one compare (the index's);
    a value not known costs a second only at len; p[0:n:0] is one load"""
    proc, obj = _compile(tmp_path, """
void cut([:0]char s, unsigned i) { s[i] = '\\0'; }
void put([:0]char s, unsigned i, char c) { s[i] = c; }
[:0]char mk(inout char *p, unsigned n) { return p[0:n:0]; }
""", "-O2")
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    fn = lambda name: dis.split(f"<{name}>:")[1].split(">:")[0]
    assert fn("cut").count("udf") == 1, dis
    assert fn("put").count("udf") == 2, dis
    assert fn("mk").count("udf") == 1 and fn("mk").count("ldrb") == 1, dis


STRNLEN_DECL = "typedef unsigned size_t;\nsize_t strnlen(char *s, size_t max);\n"
STRNLEN_PROVEN = STRNLEN_DECL + """
unsigned len(char *p, unsigned m)
{
  unsigned n = strnlen(p, m);
  if (n == m)
    return 0;
  return p[0:n:0].len;           /* p[n] is strnlen's zero */
}
static inline __attribute__((always_inline)) unsigned plen(char *p, unsigned m)
{
  unsigned n = strnlen(p, m);
  if (n == m)
    return 0;                    /* the inlined return slot: written twice */
  return n;
}
unsigned via_slot(char *p)
{
  unsigned n = plen(p, 64);
  if (n == 0)
    return 0;
  return p[0:n:0].len;
}
/* dirname's end: an index counted down from len - 1, plus one, is <= len */
unsigned cut([:0]char s)
{
  unsigned i;
  if (s.len == 0)
    return 0;
  i = s.len - 1;
  while (i > 0 && s[i] == '/')
    i--;
  while (i > 0 && s[i] != '/')
    i--;
  s[i + 1] = 0;
  return i;
}
"""


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_vrp_proves_strnlen_zero_and_end(tmp_path, opt):
    """ssa:vrp: strnlen(p, m) < m reads a zero at p[n] (through an inlined
    function's return slot too), and `i + 1 <= len` for i below len"""
    proc, obj = _compile(tmp_path, STRNLEN_PROVEN, opt)
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    assert "udf" not in dis, dis


STRNLEN_KEPT = {
    "written": "void f(inout char *p, unsigned m) { unsigned n = strnlen(p, m); if (n == m) return; p[n] = 'x'; use(p[0:n:0]); }",
    "call": "void f(inout char *p, unsigned m) { unsigned n = strnlen(p, m); if (n == m) return; touch(p); use(p[0:n:0]); }",
    "no_test": "void f(inout char *p, unsigned m) { unsigned n = strnlen(p, m); use(p[0:n:0]); }",
    "other_bound": "void f(inout char *p, unsigned m, unsigned k) { unsigned n = strnlen(p, m); if (n == k) return; use(p[0:n:0]); }",
    "other_string": "void f(inout char *p, char *q, unsigned m) { unsigned n = strnlen(q, m); if (n == m) return; use(p[0:n:0]); }",
    "slot_written": """static inline __attribute__((always_inline)) unsigned plen(inout char *p, unsigned m)
{ unsigned n = strnlen(p, m); if (n == m) return 0; p[n] = 'x'; return n; }
void f(inout char *p) { unsigned n = plen(p, 64); if (n == 0) return; use(p[0:n:0]); }""",
}


@pytest.mark.parametrize("case", sorted(STRNLEN_KEPT))
def test_vrp_keeps_strnlen_checks_it_cannot_prove(tmp_path, case):
    """the zero is gone, never was proven, or is another string's: the check stays"""
    src = STRNLEN_DECL + "void use([:0]char s);\nvoid touch(inout char *p);\n" + STRNLEN_KEPT[case]
    proc, obj = _compile(tmp_path, src, "-O2", name=case)
    assert proc.returncode == 0, proc.stderr
    assert "udf" in _disasm(obj)


STRLEN_DECL = "typedef unsigned size_t;\nsize_t strlen(char *s);\nvoid use([:0]char s);\nvoid touch(char *p);\n"
STRLEN_PROVEN = STRLEN_DECL + """
unsigned len(char *p)
{
  unsigned n = strlen(p);
  return p[0:n:0].len;           /* p[n] is strlen's zero: no test needed */
}
/* libgen's shape: "" answered before the slice */
unsigned nonempty(char *?p)
{
  unsigned n;
  if (p == nullptr || (n = strlen(p)) == 0)
    return 0;
  return p[0:n:0].len;
}
"""


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_vrp_proves_strlen_zero(tmp_path, opt):
    """ssa:vrp: n = strlen(p) reads a zero at p[n], with nothing written since"""
    proc, obj = _compile(tmp_path, STRLEN_PROVEN, opt)
    assert proc.returncode == 0, proc.stderr
    dis = _disasm(obj)
    assert "udf" not in dis, dis


STRLEN_KEPT = {
    "written": "void f(inout char *p) { unsigned n = strlen(p); p[n] = 'x'; use(p[0:n:0]); }",
    "call": "void f(inout char *p) { unsigned n = strlen(p); touch(p); use(p[0:n:0]); }",
    "other_string": "void f(inout char *p, inout char *q) { unsigned n = strlen(q); use(p[0:n:0]); }",
    "other_index": "void f(inout char *p) { unsigned n = strlen(p); if (n == 0) return; use(p[0:n - 1:0]); }",
}


@pytest.mark.parametrize("case", sorted(STRLEN_KEPT))
def test_vrp_keeps_strlen_checks_it_cannot_prove(tmp_path, case):
    """the zero is gone, is another string's, or is not at the index read: the check stays"""
    proc, obj = _compile(tmp_path, STRLEN_DECL + STRLEN_KEPT[case], "-O2", name=case)
    assert proc.returncode == 0, proc.stderr
    assert "udf" in _disasm(obj)


# The interned slice nodes live in the Sym pools, freed at the end of a unit:
# the next unit of the same process makes its own.
MODULE = """module words;
export {
typedef []const char Span;
unsigned span_len([]const char s);
}
unsigned span_len([]const char s) { return s.len; }
"""
USER = """unsigned f([]const char s);
unsigned g([]const int s, [:0]const char z);
import words;
unsigned h([]const char s, []const int t);
unsigned h([]const char s, []const int t) { return s.len + t.len; }
"""


def _tcc_in(tmp_path, *args, valgrind=False):
    cmd = ["valgrind", "-q", "--error-exitcode=99", "--leak-check=no"] if valgrind else []
    return subprocess.run([*cmd, str(TCC), *args], cwd=tmp_path, capture_output=True,
                          text=True, timeout=300)


@pytest.mark.parametrize("valgrind", [False, pytest.param(True, marks=pytest.mark.skipif(
    ASAN_ENABLED or shutil.which("valgrind") is None, reason="needs valgrind and a tcc without ASan"))], ids=["plain", "valgrind"])
def test_slices_after_a_module_built_on_demand(tmp_path, valgrind):
    (tmp_path / "words.yc").write_text(MODULE)
    (tmp_path / "use.yc").write_text(USER)
    for _ in range(2):  # the interface missing, then there
        r = _tcc_in(tmp_path, "-O2", "-c", "use.yc", valgrind=valgrind)
        assert r.returncode == 0 and not r.stderr, r.stderr
        assert (tmp_path / "words.ymi").exists()


@pytest.mark.skipif(ASAN_ENABLED or shutil.which("valgrind") is None, reason="needs valgrind and a tcc without ASan")
def test_slices_in_two_units_of_one_command(tmp_path):
    for n in "ab":
        (tmp_path / f"{n}.yc").write_text(f"unsigned {n}([]const char s, []const int t);\n"
                                          f"unsigned {n}([]const char s, []const int t) {{ return s.len + t.len; }}\n")
    r = _tcc_in(tmp_path, "-O2", "-c", "a.yc", "b.yc", valgrind=True)
    assert r.returncode == 0 and not r.stderr, r.stderr
