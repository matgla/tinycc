"""yasc programs the third batch of docs/bugs reports says are refused, or
compile without a word."""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, body, *flags):
    src = tmp_path / "d.yc"
    src.write_text("#pragma yasc\n" + body)
    return subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", str(src), "-o", str(tmp_path / "d.o"), *flags],
                          capture_output=True, text=True)


@pytest.mark.parametrize("body, says", [
    ("constexpr unsigned _BitInt(4) X = 20;\n", "does not fit"),
    ("constexpr _Bool T = 5;\n", "does not fit"),
    ("constexpr int A = 1.0f;\n", "not an integer"),
    ("constexpr _Float16 H = 3;\n", "its value is a 'int', not '_Float16'"),
    ("constexpr float F = 1.5f16;\n", "its value is a '_Float16', not 'float'"),
    ("constexpr int X = 0xffffffffffffffffULL;\n", "does not fit"),
    ("static ![]int get(void) { return 5; }\nint f(void) { return get() catch 0; }\n", "an error union holds"),
    ("static int f([]!int s) { return s[0]; }\n", "slice of error unions"),
    ("static const int g[6] = {1, 2, 3, 4, 5, 6};\nstatic const []const int bad = g[2:9];\n", "out of bounds"),
    ("static const int g[6] = {1, 2, 3, 4, 5, 6};\nstatic const []const int back = g[4:2];\n", "out of bounds"),
    ("static int first([]const char *view s) { return s[0][0]; }\n"
     "int f(void) { const char *?a[2] = {\"ok\", nullptr}; []const char *?view s = a; return first(s); }\n",
     "does not convert"),
    ("void take([]int *owned s);\nvoid f(void) { int x = 1; int *a[1] = {&x}; take(a); }\n", "does not convert"),
])
def test_refused(tmp_path, body, says):
    proc = _cc(tmp_path, body)
    assert proc.returncode != 0 and says in proc.stderr, proc.stderr


def test_half_constants_are_accepted(tmp_path):
    proc = _cc(tmp_path, "constexpr _Float16 H = 1.5f16;\nconstexpr __bf16 B = 2.0bf16;\n"
                         "_Static_assert(sizeof(H) == 2 && sizeof(B) == 2, \"size\");\n")
    assert proc.returncode == 0, proc.stderr


def test_storing_an_int_into_an_error_union_is_no_sign_conversion(tmp_path):
    proc = _cc(tmp_path, "int f(int v);\nint f(int v) { !int r = v; return r catch 0; }\n", "-Wsign-conversion")
    assert proc.returncode == 0 and "may change the sign" not in proc.stderr, proc.stderr


def _params(n):
    return ", ".join(f"char *a{i}" for i in range(1, n + 1))


@pytest.mark.parametrize("body, says", [
    (f"char *borrows(a28) pick({_params(28)});\n", "first 27 parameters"),
    ("constexpr int sq(int x) { return x * x; }\nint bump(void);\nint run(void) { return sq(bump\n  ()); }\n",
     "no side effects"),
    ("constexpr int sq(int x) { return x * x; }\nint bump(void);\nint run(void) { int (*f)(void) = bump; "
     "return sq((*f)()); }\n", "no side effects"),
    ("void (*h(void))(literal int x);\n", "literal"),
    ("void g(void (*cb)(literal int x));\n", "literal"),
    ("module m;\nenum PrivE { A = 1 };\nexport public { struct Pub { enum PrivE e : 3; }; }\n", "private"),
])
def test_refused_more(tmp_path, body, says):
    proc = _cc(tmp_path, body)
    assert proc.returncode != 0 and says in proc.stderr, proc.stderr


@pytest.mark.parametrize("body", [
    "constexpr int sq(int x) { return x * x; }\nint f(int y) { return sq((y) + 1); }\n",
    "int f(void) { int inout = 0; inout = 5; return (inout) + 1; }\n",
    "static void set(?\\\nout int *p) { if (p) *p = 1; }\nvoid f(void) { int x; set(&x); }\n",
    "int f(const char *@\\\n(const, view) s) { return s[0]; }\n",
    "#define EZZB (251)\nint f(void) { return cast<as(int)>(error.EZZB); }\n",
    "#define EZZC ((3))\nstatic inline int g(void) { return cast<as(int)>(error.EZZC); }\nint f(void) { return g(); }\n",
])
def test_accepted(tmp_path, body):
    for level in ("-O0", "-O2"):
        proc = _cc(tmp_path, body, level)
        assert proc.returncode == 0, proc.stderr


def test_exports_with_initializers_and_typeof(tmp_path):
    proc = _cc(tmp_path, "module m;\nexport {\n  int cl_val = (int){ 42 };\n"
                         "  const int *cl_ptr = (const int[]){ 10, 20 };\n"
                         "  enum E : __typeof__(1) { EA = 1, EB = 2 };\n}\n")
    assert proc.returncode == 0, proc.stderr


def test_the_header_of_a_constexpr_if_typedef_is_c(tmp_path):
    body = ("module m;\nexport public {\n  typedef int (*?fn_t)(int);\n  constexpr if (__arm__) {\n"
            "    typedef int (*?cfn_t)(int);\n  }\n  int m_f(void);\n}\nint m_f(void) { return 1; }\n")
    proc = _cc(tmp_path, body, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    header = (tmp_path / "inc" / "d.h").read_text() if (tmp_path / "inc" / "d.h").exists() else \
        (tmp_path / "inc" / "m.h").read_text()
    assert "?" not in header, header


def test_an_import_is_no_other_modules_constant(tmp_path):
    (tmp_path / "me.yc").write_text("module me export public { enum { LIMIT = 77 }; }\n")
    (tmp_path / "ma.yc").write_text("module ma export public { constexpr int LIMIT = 10; int a_get(void); }\n"
                                    "int a_get(void) { return 1; }\n")
    proc = _cc(tmp_path, "import me: LIMIT;\nimport ma as other;\nint rd(void) { return LIMIT; }\n",
               f"-I{tmp_path}")
    assert proc.returncode != 0 and "more than one module" in proc.stderr, proc.stderr


def test_a_struct_and_a_union_tag_are_two(tmp_path):
    (tmp_path / "moda.yc").write_text("module moda;\nexport public { struct Foo; void takes_foo(struct Foo *p); }\n"
                                      "struct Foo { int x; };\nvoid takes_foo(struct Foo *p) { unused(p); }\n")
    (tmp_path / "modb.yc").write_text("module modb;\nexport public { union Foo { int a; }; }\n")
    proc = _cc(tmp_path, "import moda *;\nimport modb *;\nvoid test(struct Foo *p) { takes_foo(p); }\n",
               f"-I{tmp_path}")
    assert "redeclaration" not in proc.stderr, proc.stderr


@pytest.mark.parametrize("body", [
    "char *owned make(void);\nbool f(void) { return make(); }\n",
    "char *owned make(void);\nvoid f(void) { bool b = make(); unused(b); }\n",
    "char *owned make(void);\nstatic void take(bool b) { unused(b); }\nvoid f(void) { take(make()); }\n",
])
def test_an_owned_result_is_not_lost_in_a_bool(tmp_path, body):
    proc = _cc(tmp_path, body, "-Wlifetime")
    assert proc.returncode != 0 and "never freed" in proc.stderr, proc.stderr


def test_a_whole_reexport_is_not_narrowed_by_a_list(tmp_path):
    (tmp_path / "mw.yc").write_text("module mw export public { inline int one(void) { return 1; }\n"
                                    "  inline int two(void) { return 2; } }\n")
    for order in ("  import mw: one;\n  import mw;\n", "  import mw;\n  import mw: one;\n"):
        (tmp_path / "uc.yc").write_text(f"module uc export public {{\n{order}}}\n")
        proc = _cc(tmp_path, "import uc;\nint f(void) { return uc.one() + uc.two(); }\n", f"-I{tmp_path}")
        assert proc.returncode == 0, proc.stderr


def test_an_attribute_before_a_parenthesized_name_keeps_it(tmp_path):
    proc = _cc(tmp_path, "module p export public {\n  int zzz(void);\n"
                         "  int (* __attribute__((unused)) cb)(int);\n}\n"
                         "int zzz(void) { return 1; }\nint (*cb)(int);\n",
               f"-fmodule-header={tmp_path / 'hdr'}")
    assert proc.returncode == 0, proc.stderr
    (tmp_path / "u.yc").write_text("module u export public { import p: cb; }\n")
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", str(tmp_path / "u.yc"), "-o", str(tmp_path / "u.o"),
                           f"-fmodule-dir={tmp_path}", f"-fmodule-header={tmp_path / 'hdr'}", f"-I{tmp_path}"],
                          capture_output=True, text=True)
    assert "cb" in "".join(h.read_text() for h in (tmp_path / "hdr").rglob("u.h")), proc.stderr
