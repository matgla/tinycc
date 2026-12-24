"""yasc `constexpr`: a compile-time constant with no storage, and a macro.

`constexpr T NAME = <constant expression>` is checked (integer type, value fits
T) and folded by the compiler: it makes no symbol, and the compiler defines an
object-like macro of the name - the value spelled with the declared type's
suffix - so every reader sees it exactly like the `#define` it replaces: in
expressions, in `case` labels and file-scope array bounds, in `#if`, in
`#ifndef` include guards.  An `#undef` or a redefinition with another value is
an error: the name must mean one thing.  Design: libs/libc/docs/macros_and_modules.md,
"Kind 1 without `#define`: `constexpr` constants".
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
NM = shutil.which("arm-none-eabi-nm")
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _compile(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text("#pragma yasc\n" + body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-ccompat", "-Wno-missing-prototypes", "-c", *flags, str(src),
         "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


def _error_text(proc):
    assert proc.returncode != 0, "expected a compile error"
    return proc.stderr


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_value_no_storage(tmp_path, opt):
    """The constants fold into every use; none of the names is a symbol."""
    body = (
        "constexpr int X = 1;\n"
        "constexpr unsigned MASK = 65280;\n"
        "constexpr long long LL = 5000000000;\n"
        "constexpr int NEG = -5;\n"
        "int arr[X + 2];\n"
        "int f(int c)\n{\n"
        "  switch (c) {\n"
        "  case X: return MASK;\n"
        "  default: return NEG + 7;\n"
        "  }\n"
        "}\n"
        "long long g(void) { return LL; }\n"
    )
    proc = _compile(tmp_path, body, opt)
    assert proc.returncode == 0, proc.stderr
    if NM:
        nm = subprocess.run([NM, str(tmp_path / "t.o")], capture_output=True, text=True)
        names = {line.split()[2] for line in nm.stdout.splitlines() if len(line.split()) == 3}
        for hidden in ("X", "MASK", "LL", "NEG"):
            assert hidden not in names, f"'constexpr' constant {hidden} must not get storage"


def test_preprocessor_guards(tmp_path):
    """Visible to the preprocessor: an #ifndef guard and an #if branch."""
    body = (
        "#ifndef LIMIT\n"
        "constexpr int LIMIT = 4096;\n"
        "#endif\n"
        "#define BIG_ARRAY (LIMIT * 2)\n"
        "static const int sizes[] = { BIG_ARRAY };\n"
        "#if LIMIT >= 4096\n"
        "int wide(void) { return 1; }\n"
        "#else\n"
        "int wide(void) { return 0; }\n"
        "#endif\n"
        "int use(void) { return sizes[0] + wide(); }\n"
    )
    proc = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr


def test_negative_expansion(tmp_path):
    """A negative value expands validly: #if, case labels, expressions."""
    body = (
        "constexpr int NEG = -5;\n"
        "#if NEG < 0\n"
        "int f(int c)\n{\n  switch (c) {\n  case NEG: return 1;\n  default: return NEG + NEG;\n  }\n}\n"
        "#endif\n"
    )
    proc = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("body,expected", [
    ("constexpr int V;\nint f(void) { return V; }", "needs a value"),
    ("int h(void);\nconstexpr int Y = h();\nint f(void) { return Y; }", "constant expression expected"),
    ("constexpr unsigned char C = 300;\nint f(void) { return C; }", "does not fit its declared type"),
    ("constexpr int X = 1;\n#undef X\nint f(void) { return X; }", "cannot be undefined"),
    ("constexpr int X = 1;\n#define X 3\nint f(void) { return X; }", "cannot be redefined"),
    ("void f(void) { constexpr int L = 1; }", "wants file scope"),
    ("constexpr typedef int T;\nint f(void) { return 0; }", "does not make a typedef"),
    ("constexpr int fn(void) { int x = 1; return x; }", "its body is one 'return EXPR;'"),
], ids=["no-value", "not-constant", "does-not-fit", "undef", "redefined-other", "local", "typedef", "function"])
def test_error(tmp_path, expected, body):
    proc = _compile(tmp_path, body)
    assert expected in _error_text(proc), proc.stderr


def test_same_redefinition_ok(tmp_path):
    """A `#define` agreeing with the value is fine: one meaning, no warning."""
    body = (
        "constexpr int X = 1;\n"
        "#define X 1\n"
        "int f(void) { return X; }\n"
    )
    proc = _compile(tmp_path, body)
    assert proc.returncode == 0 and "redefined" not in proc.stderr, proc.stderr


def test_c_mode_unchanged(tmp_path):
    """Regular C keeps C23's meaning: `constexpr` is const storage."""
    src = tmp_path / "c.c"
    src.write_text("constexpr int X = 1;\nint f(void) { return X; }\n")
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", "-ccompat", "-c", str(src),
         "-o", str(tmp_path / "c.o")],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stderr


def _compile_c(tmp_path, body):
    src = tmp_path / "c.c"
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", "-ccompat", "-c", str(src),
         "-o", str(tmp_path / "c.o")],
        capture_output=True,
        text=True,
    )


def test_c_may_undef_a_header_constexpr(tmp_path):
    """A C unit keeps C's #undef: gnulib's regex.h takes <limits.h>'s
    RE_DUP_MAX away to define its own, and the generated header marks it
    constexpr.  Only a yasc unit holds the name to one meaning."""
    body = (
        "#define LIM 255\n"
        "#pragma tcc yasc_constexpr LIM\n"
        "#undef LIM\n"
        "#define LIM (0x7fff)\n"
        "int f(void) { return LIM; }\n"
    )
    proc = _compile_c(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_c_redefining_a_header_constexpr_warns(tmp_path):
    """Without the #undef, C's usual warning, not the yasc error."""
    body = (
        "#define LIM 255\n"
        "#pragma tcc yasc_constexpr LIM\n"
        "#define LIM 3\n"
        "int f(void) { return LIM; }\n"
    )
    proc = _compile_c(tmp_path, body)
    assert proc.returncode == 0 and "LIM redefined" in proc.stderr, proc.stderr


LIBC_LIMITS = """\
#ifndef YASC_MODULE_LIMITS_H
#define YASC_MODULE_LIMITS_H
#define CHAR_BIT 8
#define SCHAR_MAX 127
#define INT_MAX 2147483647
#define PATH_MAX 128
#ifdef __TINYC__
#pragma tcc yasc_constexpr CHAR_BIT
#pragma tcc yasc_constexpr SCHAR_MAX
#pragma tcc yasc_constexpr INT_MAX
#pragma tcc yasc_constexpr PATH_MAX
#endif
#endif
"""


@pytest.mark.parametrize("yasc", [True, False], ids=["yasc", "c"])
def test_compiler_limits_h_keeps_libc_module_constants(tmp_path, yasc):
    """The compiler's <limits.h> include_nexts the libc one; a libc
    <limits.h> written by a yasc module has every limit as a constexpr
    constant, so the compiler's never #undefs or redefines them."""
    libc = tmp_path / "libc"
    libc.mkdir()
    (libc / "limits.h").write_text(LIBC_LIMITS)
    src = tmp_path / "t.c"
    src.write_text(("#pragma yasc\n" if yasc else "") + "#include <limits.h>\n"
                   "_Static_assert(CHAR_BIT == 8 && SCHAR_MAX == 127 && INT_MAX == 2147483647, \"limits\");\n"
                   "int f(void) { return PATH_MAX + CHAR_BIT; }\n")
    proc = subprocess.run(
        [str(TCC), "-nostdinc", "-isystem", str(ROOT / "include"), "-isystem", str(libc), "-ccompat",
         "-Wno-missing-prototypes", "-c", str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


# ---- the module boundary: an exported constant crosses as its `#define` ----

MODULE = """module m export public {
  constexpr int M_LIM = 4096;
  constexpr int NEG = -5;
  int f(void);
}

constexpr int PRIV = 7;
constexpr int ALIAS = M_LIM + 1;
int f(void) { return M_LIM + PRIV + NEG + ALIAS; }
"""

HEADER = """\
/* C header of yasc module m (m.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_M_H
#define YASC_MODULE_M_H

#ifndef YASC_MODULE_M_BLOCKS

#define M_LIM 4096
#define NEG -5
#ifdef __TINYC__ /* tcc: these are constexpr constants, never redefined */
#pragma tcc yasc_constexpr M_LIM
#pragma tcc yasc_constexpr NEG
#endif
#endif

#ifdef __YASC__
#pragma yasc import m
#else
int f(void);
#endif

#endif
"""


def _module(tmp_path, body, *flags, name="m"):
    src = tmp_path / (name + ".yc")
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}", *flags, str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def test_exported_constexpr_crosses_into_an_importer(tmp_path):
    """The importer gets the macro: #if branches on it, expressions use it."""
    proc = _module(tmp_path, MODULE)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    proc = _module(
        tmp_path,
        "module u;\n"
        "import m;\n"
        "#if M_LIM >= 4096\n"
        "export public {\n"
        "  int g(void);\n"
        "  int wrong(void);\n"
        "}\n"
        "\n"
        "int g(void) { return M_LIM + NEG; }\n"
        "#else\n"
        "#endif\n",
        name="u",
    )
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_private_constexpr_stays_out(tmp_path):
    """A `constexpr` the module does not export is private: no macro there."""
    proc = _module(tmp_path, MODULE)
    assert proc.returncode == 0, proc.stderr
    proc = _module(tmp_path, "module u;\nimport m;\nint h(void) { return PRIV; }\n", name="u")
    assert "'PRIV' undeclared" in proc.stderr, proc.stderr


def test_define_goes_into_the_c_header(tmp_path):
    """-fmodule-header= writes the `#define` line where c_header blocks sit;
    no declaration crosses - the macro is the C-side contract."""
    proc = _module(tmp_path, MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert (tmp_path / "inc" / "m.h").read_text() == HEADER


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_c_header_serves_gcc(tmp_path):
    """A C consumer gets the constants from the generated header: #if and use."""
    proc = _module(tmp_path, MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    use = tmp_path / "use.c"
    use.write_text(f'#include "{tmp_path / "inc" / "m.h"}"\n'
                   "#if NEG < 0\nint ok(void) { return M_LIM; }\n#endif\n")
    out = subprocess.run([GCC, "-std=c99", "-Wall", "-pedantic", "-c", str(use),
                         "-o", str(tmp_path / "use.o")], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr


def test_values_conflicting_across_modules(tmp_path):
    """Two modules exporting one name with different values: an error at the
    second import, not a silent divergence - as redefining one would be."""
    assert _module(tmp_path, "module a export public {\n  constexpr int SHARED = 1;\n}\n\n", name="a").returncode == 0
    proc = _module(tmp_path, "module b export public {\n  constexpr int SHARED = 2;\n}\n\n", name="b")
    assert proc.returncode == 0, proc.stderr
    proc = _module(tmp_path, "module c;\nimport a;\nimport b;\nint f(void) { return SHARED; }\n", name="c")
    assert "cannot be redefined with a different value" in proc.stderr, proc.stderr


# ---- `M.NAME`: an exported constant by its module's name ----

def test_qualified_constexpr(tmp_path):
    """`m.M_LIM` is m's constant, as `m.f` is m's function: in expressions,
    `case` labels and static assertions, through `as`, a name list and a
    dotted module name.  The name after `m.` is read before it expands."""
    assert _module(tmp_path, MODULE).returncode == 0
    lim = _module(tmp_path, "module lib.lim export public {\n  constexpr int L = 3;\n}\n\n", name="lim")
    assert lim.returncode == 0, lim.stderr
    proc = _module(
        tmp_path,
        "module u;\n"
        "import m;\n"
        "import m as c;\n"
        "import lib.lim;\n"
        "export public {\n  int g(int x);\n}\n\n"
        "_Static_assert(m.M_LIM == 4096, \"m.M_LIM\");\n"
        "_Static_assert(c.NEG == -5, \"c.NEG\");\n"
        "_Static_assert(lib.lim.L == 3, \"lib.lim.L\");\n"
        "_Static_assert(M_LIM == 4096, \"plain name still the macro\");\n"
        "int g(int x) {\n"
        "  switch (x) {\n"
        "  case m.M_LIM: return m.f() + m.NEG;\n"
        "  default: return c.M_LIM - lib.lim.L;\n"
        "  }\n"
        "}\n",
        name="u",
    )
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_qualified_constexpr_name_list(tmp_path):
    """`import m: M_LIM;` lists a constant as it lists a function."""
    assert _module(tmp_path, MODULE).returncode == 0
    proc = _module(tmp_path, "module u;\nimport m: M_LIM, f;\n"
                   "export public {\n  int g(void);\n}\n\n"
                   "int g(void) { return M_LIM + m.M_LIM + f(); }\n", name="u")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_constexpr_name_list_after_its_macro_is_defined(tmp_path):
    """`import m: M_LIM;` after an import that already brought M_LIM's macro
    (a module importing m): the list names it, it does not expand it."""
    assert _module(tmp_path, MODULE).returncode == 0
    proc = _module(tmp_path, "module v;\nimport m;\nexport public {\n  constexpr int V = m.M_LIM;\n}\n\n",
                   name="v")
    assert proc.returncode == 0, proc.stderr
    proc = _module(tmp_path, "module u;\nimport v;\nimport m: M_LIM, NEG;\n"
                   "export public {\n  int g(void);\n}\n\n"
                   "int g(void) { return M_LIM + NEG + V; }\n", name="u")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


@pytest.mark.parametrize("use, expected", [
    ("m.PRIV", "module 'm' has no export 'PRIV'"),
    ("m.NOSUCH", "module 'm' has no export 'NOSUCH'"),
])
def test_qualified_constexpr_not_exported(tmp_path, use, expected):
    """A private constant is no export of m, by any spelling."""
    assert _module(tmp_path, MODULE).returncode == 0
    proc = _module(tmp_path, f"module u;\nimport m;\nint h(void) {{ return {use}; }}\n", name="u")
    assert expected in proc.stderr, proc.stderr


def test_qualified_constexpr_in_macro_argument(tmp_path):
    """`m.M_LIM` in a C macro's argument (syslog's LOG_UPTO(syslog.LOG_ERR)):
    the argument is expanded before the parser reads it, and the name after
    `m.` still is m's constant, not its value glued to `m.`."""
    assert _module(tmp_path, MODULE).returncode == 0
    proc = _module(
        tmp_path,
        "module u;\n"
        "import m;\n"
        "export public {\n  int g(void);\n}\n\n"
        "#define TWICE(x) ((x) * 2)\n"
        "#define LIM_OF(mod) mod.M_LIM\n"
        "_Static_assert(TWICE(m.M_LIM) == 8192, \"argument\");\n"
        "_Static_assert(TWICE(TWICE(m.NEG)) == -20, \"nested argument\");\n"
        "_Static_assert(LIM_OF(m) == 4096, \"in a macro body\");\n"
        "int g(void) { return TWICE(m.f()) + TWICE(m.M_LIM); }\n",
        name="u",
    )
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
