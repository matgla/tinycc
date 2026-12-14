"""yasc forms for what `#pragma yasc c_header` blocks held (docs/yasc_modules.md):

- constexpr strings (`constexpr char NAME[] = "..."`), joined from other
  constexpr strings C's way (`P64 "d"`, `m.A "b"`: the header keeps that
  spelling, so per-target names stay right), and pointers made of an
  integer (`constexpr sighandler_t SIG_ERR = unsafe_cast<fn(...)>(-1)`);
- a constexpr's C header text keeps the source's spelling (`0040000`,
  `(1 << 0)`, `200112L`) when C gives it the declared type, and the same
  constant may be declared again with the same value;
- a file-scope `constexpr if (__arm__) { ... } else { ... }`: this target's arm
  compiled, every arm in the C header under `#if`; the target words are 0 on
  the other targets;
- an #include inside an export block re-exports the header;
- `alias T f(auto *r, auto a) = target(a, r)`: an argument list and generic
  parameters (ckd_add).
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")
OBJDUMP = shutil.which("arm-none-eabi-objdump")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, name, body, *flags, ext=".yc"):
    src = tmp_path / (name + ext)
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", "-O1", f"-fmodule-dir={tmp_path / 'ifc'}", *flags, str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _module(tmp_path, body, name="m"):
    proc = _cc(tmp_path, name, body, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / (name + ".h")).read_text()


def _errors(proc):
    return [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]


def _returns(tmp_path, name):
    """the constant a `return K;` function's code loads (movs/movw), as an int"""
    out = subprocess.run([OBJDUMP, "-d", str(tmp_path / (name + ".o"))], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if any("\t%s\tr0, #" % op in line for op in ("movs", "movw", "mov.w", "mov")):
            return int(line.split("#")[1].split()[0])
    raise AssertionError(out)


CONSTS = """module m;
typedef void (*?handler_t)(int);
export public {
  constexpr int O_RDONLY = 00000;
  constexpr int FLAG = (1 << 3);
  constexpr long VERSION = 200112L;
  constexpr int NEG = (-2);
  constexpr int ALSO = FLAG;
  constexpr char PATH[] = "/etc/fstab";
  constexpr char ODD[] = "a\\"b\\\\c";
  constexpr handler_t H_ERR = unsafe_cast<fn(handler_t)>(-1);
  constexpr handler_t H_DFL = unsafe_cast<fn(handler_t)>(0);
  int m_use(void);
}
int m_use(void) { return PATH[0] + (H_ERR != H_DFL) + FLAG; }
"""


def test_constexpr_header_text(tmp_path):
    text = _module(tmp_path, CONSTS)
    for line in ("#define O_RDONLY 00000", "#define FLAG (1 << 3)", "#define VERSION 200112L",
                 "#define NEG (-2)", "#define ALSO FLAG",  # names another constant: kept, as C has it
                 '#define PATH "/etc/fstab"', '#define ODD "a\\"b\\\\c"',
                 "#define H_ERR ((void (*)(int))-1)", "#define H_DFL ((void (*)(int))0)"):
        assert line + "\n" in text, line


def test_constexpr_forms_in_an_importer(tmp_path):
    _module(tmp_path, CONSTS)
    proc = _cc(tmp_path, "u", "import m;\nint f(void);\n"
                              "int f(void) { return PATH[1] + (H_ERR == H_DFL) + FLAG + ALSO + sizeof(ODD); }\n")
    assert proc.returncode == 0, proc.stderr


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_constexpr_header_serves_gcc(tmp_path):
    _module(tmp_path, CONSTS)
    use = tmp_path / "use.c"
    use.write_text(f'#include "{tmp_path}/inc/m.h"\nint g(void) {{ return PATH[0] + (H_ERR != H_DFL) + VERSION; }}\n')
    out = subprocess.run([GCC, "-c", "-Wno-unknown-pragmas", str(use), "-o", str(tmp_path / "use.o")],
                         capture_output=True, text=True)
    assert out.returncode == 0, out.stderr


def test_constexpr_repeated_with_the_same_value(tmp_path):
    proc = _cc(tmp_path, "p", "#pragma yasc\nconstexpr int A = 1;\nconstexpr int A = 1;\nint f(void);\n"
                              "int f(void) { return A; }\n")
    assert proc.returncode == 0, proc.stderr
    proc = _cc(tmp_path, "p", "#pragma yasc\nconstexpr int A = 1;\nconstexpr int A = 2;\n")
    assert "cannot be redefined with a different value" in "\n".join(_errors(proc))
    # a C header's #define of the same spelling (and its pragma) first: the same macro
    proc = _cc(tmp_path, "q", "module q;\n#define LIM 0x7fffffff\n#pragma tcc yasc_constexpr LIM\n"
                              "export public {\n  constexpr int LIM = 0x7fffffff;\n}\n")
    assert proc.returncode == 0, proc.stderr
    # ... and a plain #define of the same text after it (a syscall header
    # repeating RENAME_NOREPLACE): whitespace and all, the same macro
    (tmp_path / "rn.h").write_text("#define RN (1 << 0)\n")
    proc = _cc(tmp_path, "r", f"module r;\nexport public {{\n  constexpr int RN = (1 << 0);\n}}\n"
                              f'#include "{tmp_path}/rn.h"\nint g(void);\nint g(void) {{ return RN; }}\n')
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("body", [
    "#define RN (1 << 0)\nconstexpr int RN = (1 << 0);\n",           # a C header's #define first
    "#define P \"/tmp\"\nconstexpr char P[] = \"/tmp\";\n",
    "#define MYT unsigned\nconstexpr MYT X = 3;\n",                  # a macro type still expands
])
def test_constexpr_after_a_plain_define(tmp_path, body):
    proc = _cc(tmp_path, "p", "#pragma yasc\n" + body)
    assert proc.returncode == 0, proc.stderr


# an expression spelled without parentheses of its own: the macro adds them
EXPRS = """module m;
export public {
  constexpr int SHIFT = 6;
  constexpr int ALL = (1 << SHIFT) - 1;
  constexpr int SUM = SHIFT + 1;
  constexpr int TWO = (SHIFT) + (SUM);
  constexpr int INV = ~SHIFT;
  constexpr int NEGSUM = -SHIFT + 1;
  constexpr double THIRD = 1.0 / 3.0;
  constexpr int ARMS = 0;
  constexpr if (__x86_64__) {
    constexpr int ARCH = SHIFT + 2;
  } else {
    constexpr int ARCH = SHIFT + 3;
  }
  int m_use(void);
}
_Static_assert(~ALL == -64 && SUM * 2 == 14, "in the module");
int m_use(void) { return ALL; }
"""

EXPR_CHECKS = ('_Static_assert(~ALL == -64, "ALL");\n'
               '_Static_assert(SUM * 2 == 14, "SUM");\n'
               '_Static_assert(TWO * 2 == 26, "TWO");\n'
               '_Static_assert(INV == -7 && NEGSUM * 2 == -10, "unary");\n'
               '_Static_assert(THIRD * 3.0 == 1.0 && 6.0 / THIRD == 18.0, "THIRD");\n')


def test_constexpr_expression_is_one_operand(tmp_path):
    text = _module(tmp_path, EXPRS)
    for line in ("#define ALL ((1 << SHIFT) - 1)", "#define SUM (SHIFT + 1)",
                 "#define TWO ((SHIFT) + (SUM))", "#define INV ~SHIFT", "#define NEGSUM (-SHIFT + 1)",
                 "#define THIRD (1.0 / 3.0)", "#define ARCH (SHIFT + 2)", "#define ARCH (SHIFT + 3)"):
        assert line + "\n" in text, line
    proc = _cc(tmp_path, "u", "import m *;\n" + EXPR_CHECKS +
               '_Static_assert(ARCH * 2 == 18, "ARCH");\n')
    assert proc.returncode == 0, proc.stderr
    use = tmp_path / "use.c"
    use.write_text(f'#include "{tmp_path}/inc/m.h"\n' + EXPR_CHECKS)
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-ccompat", "-c", str(use), "-o", str(tmp_path / "use.o")],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("body, message", [
    ("#define RN 1\nconstexpr int RN = (1 << 0);\n", "already a macro with another body"),
    ("#define RN (1 << 0)\nconstexpr int RN = (1 << 0);\n#define RN 2\n", "cannot be redefined"),
    ("constexpr int A = 1;\nconstexpr int A = (1);\n", "or spelling"),
])
def test_constexpr_against_another_macro(tmp_path, body, message):
    assert message in "\n".join(_errors(_cc(tmp_path, "p", "#pragma yasc\n" + body)))


@pytest.mark.parametrize("body, message", [
    ('constexpr char S[3] = "abc";\n', "longer than its array"),
    ("constexpr char S[] = 3;\n", "wants string literals and 'constexpr' strings"),
    ("int g;\nconstexpr int *P = &g + g;\n", "wants an integer constant made a pointer"),
])
def test_constexpr_form_errors(tmp_path, body, message):
    assert message in "\n".join(_errors(_cc(tmp_path, "p", "#pragma yasc\n" + body)))


JOIN = """module j;
export public {
  constexpr if (__arm__) {
    constexpr char P64[] = "ll";
  } else if (__x86_64__) {
    constexpr char P64[] = "l";
  }
  constexpr char A[] = "a";
  constexpr char PRId64[] = P64 "d";
  constexpr char TWO[] = A /* between */ "\\"q"
      A, LIT[] = "x" "y";
  int j_len(void);
}
int j_len(void) { return sizeof(PRId64) * 100 + sizeof(TWO); }
"""


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
def test_constexpr_string_joined_keeps_its_spelling(tmp_path):
    text = _module(tmp_path, JOIN, name="j")
    for line in ('#define PRId64 P64 "d"', '#define TWO A "\\"q" A',
                 '#define LIT "xy"'):  # literals only: the joined bytes, as before
        assert line + "\n" in text, line
    assert _returns(tmp_path, "j") == 4 * 100 + 5  # "lld", 'a' '"' 'q' 'a'


def test_constexpr_string_joined_by_module_names(tmp_path):
    _module(tmp_path, JOIN, name="j")
    text = _module(tmp_path, "module k;\nimport j as jj;\nexport public {\n"
                             "  constexpr char Q[] = jj.PRId64 \"|\" jj.A;\n}\n", name="k")
    assert "#include <j.h>\n" in text and '#define Q PRId64 "|" A\n' in text
    proc = _cc(tmp_path, "u", "import k;\nimport j: A;\nchar q[] = k.Q;\nchar r[] = A \"-\" k.Q;\nint f(void);\n"
                              "int f(void) { return sizeof(q) * 100 + sizeof(r); }\n")
    assert proc.returncode == 0, proc.stderr
    if OBJDUMP:
        assert _returns(tmp_path, "u") == 6 * 100 + 8  # "lld|a", "a-lld|a"


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_constexpr_string_joined_on_another_target(tmp_path):
    _module(tmp_path, JOIN, name="j")
    src = f'#include "{tmp_path}/inc/j.h"\n#define PRId64 P64 "d"\nconst char *x = PRId64;\n'
    out = subprocess.run([GCC, "-E", "-P", "-"], input=src, capture_output=True, text=True)
    assert 'const char *x = "l" "d";' in out.stdout, out.stdout + out.stderr
    out = subprocess.run([GCC, "-c", "-Wall", "-Werror", "-Wno-unknown-pragmas", "-x", "c", "-", "-o",
                          str(tmp_path / "g.o")], input=src, capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    # tcc reads the header with the same #define after it: the same macro
    (tmp_path / "c.c").write_text(src)
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-ccompat", "-c", str(tmp_path / "c.c"), "-o",
                           str(tmp_path / "c.o")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("body, message", [
    ('constexpr char S[] = NOPE "d";\n', "'NOPE' is not a 'constexpr' string"),
    ('constexpr int N = 4;\nconstexpr char S[] = N "d";\n', "wants string literals and 'constexpr' strings"),
    ('constexpr int N = 4;\nconstexpr char S[] = "d" N;\n', "wants string literals and 'constexpr' strings"),
    ('constexpr char A[] = "ab";\nconstexpr char S[3] = A "c";\n', "longer than its array"),
])
def test_constexpr_string_joined_errors(tmp_path, body, message):
    assert message in "\n".join(_errors(_cc(tmp_path, "p", "#pragma yasc\n" + body)))


def test_constexpr_string_joined_bad_module_name(tmp_path):
    _module(tmp_path, JOIN, name="j")
    proc = _cc(tmp_path, "p", 'module p;\nimport j;\nexport public {\n  constexpr char S[] = j.NOPE "d";\n}\n')
    assert "module 'j' has no export 'NOPE'" in "\n".join(_errors(proc))


TARGET = """module t;
export public {
  constexpr if (__arm__) {
    constexpr int O_DIRECTORY = 0040000;
  } else if (__x86_64__) {
    constexpr int O_DIRECTORY = 0200000;
  } else {
    constexpr int O_DIRECTORY = 1;
  }
  int t_dir(void);
}
int t_dir(void) { return O_DIRECTORY; }
"""


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
def test_constexpr_if_compiles_this_targets_arm(tmp_path):
    text = _module(tmp_path, TARGET, name="t")
    assert ("#if __arm__\n#define O_DIRECTORY 0040000\n#elif __x86_64__\n#define O_DIRECTORY 0200000\n"
            "#else\n#define O_DIRECTORY 1\n#endif\n") in text
    # tcc's marks, once a name, where gcc does not read them
    assert "#ifdef __TINYC__" in text and text.count("#pragma tcc yasc_constexpr O_DIRECTORY\n") == 1
    assert _returns(tmp_path, "t") == 0o40000
    # an importer reads the group under its own target; the other target's word is 0 here
    proc = _cc(tmp_path, "u", "import t;\nint f(void);\nint f(void) { return O_DIRECTORY + __x86_64__ * 100 + __arm__; }\n")
    assert proc.returncode == 0, proc.stderr
    assert _returns(tmp_path, "u") == 0o40000 + 1


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_constexpr_if_header_on_another_target(tmp_path):
    _module(tmp_path, TARGET, name="t")
    out = subprocess.run([GCC, "-E", "-P", "-"], input=f'#include "{tmp_path}/inc/t.h"\nint x = O_DIRECTORY;\n',
                         capture_output=True, text=True)
    assert "int x = 0200000;" in out.stdout, out.stdout + out.stderr


@pytest.mark.parametrize("body, message", [
    ("constexpr if (__arm__) {\n  int f(void);\n}\n", "holds constexpr declarations, typedefs and word aliases only"),
    ("constexpr if (__arm__) {\n  constexpr if (1) { constexpr int A = 1; }\n}\n", "inside another"),
    ("constexpr if (__arm__) {\n  constexpr int A = 1;\n", "has no closing '}'"),
])
def test_constexpr_if_errors(tmp_path, body, message):
    assert message in "\n".join(_errors(_cc(tmp_path, "p", "#pragma yasc\n" + body)))


def test_include_in_export_block_is_re_exported(tmp_path):
    (tmp_path / "pub.h").write_text("#define PUB_MAGIC 7\n")
    (tmp_path / "priv.h").write_text("#define PRIV_MAGIC 9\n")
    body = f"""module w;
#include <stddef.h>
export public {{
  #include "{tmp_path}/pub.h"
  int w_get(void);
}}
export private {{
  #include "{tmp_path}/priv.h"
  int w_q(void);
}}
int w_get(void) {{ return PUB_MAGIC; }}
int w_q(void) {{ return PRIV_MAGIC; }}
"""
    public = _module(tmp_path, body, name="w")
    private = (tmp_path / "inc" / "private" / "__w.h").read_text()
    assert "pub.h" in public and "priv.h" not in public and "stddef.h" not in public
    assert "priv.h" in private
    proc = _cc(tmp_path, "u", "import w;\nint g(void);\nint g(void) { return PUB_MAGIC + PRIV_MAGIC; }\n")
    assert proc.returncode == 0, proc.stderr


CKD = """module ck;
int a; /* a global named like a parameter: the list still names the parameters */
export public {
  alias bool ckd_add(auto *r, auto a, auto b) = __builtin_add_overflow(a, b, r);
  alias bool ckd_sub(auto *r, auto a, auto b) = __builtin_sub_overflow(a, b, r);
}
"""


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
def test_alias_argument_list(tmp_path):
    text = _module(tmp_path, CKD, name="ck")
    assert "#define ckd_add(r, a, b) __builtin_add_overflow(a, b, r)\n" in text
    assert "#define ckd_sub(r, a, b) __builtin_sub_overflow(a, b, r)\n" in text
    proc = _cc(tmp_path, "u", "import ck *;\nint f(void);\n"
                              "int f(void) { int r = 0; bool o = ckd_sub(&r, 10, 3); return r * 2 + (o ? 1 : 0); }\n")
    assert proc.returncode == 0, proc.stderr
    assert _returns(tmp_path, "u") == 14
    proc = _cc(tmp_path, "v", "import ck as c;\nint f(void);\n"
                              "int f(void) { unsigned char s = 0; return c.ckd_add(&s, 200, 100) ? s : 0; }\n")
    assert proc.returncode == 0, proc.stderr
    assert _returns(tmp_path, "v") == 44


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
def test_alias_argument_list_typed(tmp_path):
    body = "#pragma yasc\nint sub(int a, int b);\nint sub(int a, int b) { return a - b; }\n" \
           "alias int bus(int b, int a) = sub(a, b);\nint f(void);\nint f(void) { return bus(1, 10); }\n"
    proc = _cc(tmp_path, "p", body)
    assert proc.returncode == 0, proc.stderr


ALIAS_HEAD = "#pragma yasc\nalias bool ck(auto *r, auto a, auto b) = __builtin_add_overflow(a, b, r);\n"


@pytest.mark.parametrize("body, message", [
    (ALIAS_HEAD + "int f(void) { int r = 0; return ck(&r, 1); }\n", "takes 3 arguments, not 2"),
    (ALIAS_HEAD + "int f(void) { return ck != 0; }\n", "it can only be called"),
    ("#pragma yasc\nalias bool ck(auto *r, auto a, auto b) = __builtin_add_overflow(a, a, r);\n", "passed twice"),
    ("#pragma yasc\nalias bool ck(auto *r, auto a, auto b) = __builtin_add_overflow(a, r);\n", "'b' is not passed"),
    ("#pragma yasc\nalias bool ck(auto *r, auto a) = __builtin_add_overflow(a, x, r);\n", "'x' is not one"),
    ("#pragma yasc\nint sub(int a, long b);\nalias int bus(int b, int a) = sub(a, b);\n",
     "goes to an argument of type 'long'"),
    ("#pragma yasc\nint h(auto x);\n", "'auto' takes the type of an initializer"),
])
def test_alias_argument_list_errors(tmp_path, body, message):
    assert message in "\n".join(_errors(_cc(tmp_path, "p", body)))


# nonnull comes from `?`: a pointer parameter without it is never null, and
# C callers' -Wnonnull hears it from the generated header (no __yl_nonnull is
# written in yasc; regular C keeps its own)
NN_MODULE = """module nn;
export public {
  int nn_f(char *s, char *?t, int n, void (*cb)(void), int *?const_ok);
#pragma tcc c_begin
  int nn_c(char *p);
#pragma tcc c_end
}
int nn_f(char *s, char *?t, int n, void (*cb)(void), int *?const_ok) { unused(t, const_ok, cb); return s[0] + n; }
int nn_c(inout char *?p) { return p ? 1 : 0; }
"""


def test_module_header_derives_nonnull(tmp_path):
    text = _module(tmp_path, NN_MODULE, name="nn")
    assert "int nn_f(char const * s, char const * t, int n, void(* cb) (void), int const * const_ok) " \
           "__attribute__((__nonnull__(1, 4)));" in text, text
    assert "int nn_c(char * p);\n" in text, text  # regular C: nothing derived


def test_yasc_c_header_derives_nonnull(tmp_path):
    inc = tmp_path / "inc"
    (inc / "yasc").mkdir(parents=True)
    (inc / "yasc" / "n.h").write_text(
        "#pragma yasc\n#pragma once\n"
        "int n_f(char *s, char *?t, int (*cb)(int), int a[4], int b[?4]);\n"
        "#pragma tcc c_begin\nint n_c(char *p);\n#pragma tcc c_end\n"
        "#ifdef __YASC__\nint n_y(char *p);\n#else\nint n_y(char *p, int len);\n#endif\n")
    proc = subprocess.run([str(TCC), "-yasc-c-header", "yasc/n.h"], cwd=inc, capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    assert "int n_f(const char *s, const char *t, int (*cb)(int), const int a[4], const int b[4]) " \
           "__yl_nonnull(1, 3, 4);" in proc.stdout, proc.stdout
    assert "int n_c(char *p);\n" in proc.stdout, proc.stdout              # a c_begin region is C
    assert "int n_y(const char *p, int len);\n" in proc.stdout, proc.stdout  # the C arm is C


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_derived_nonnull_warns_c_callers(tmp_path):
    _module(tmp_path, NN_MODULE, name="nn")
    use = tmp_path / "use.c"
    use.write_text(f'#include "{tmp_path}/inc/nn.h"\nvoid cb(void);\nint g(void) {{ return nn_f(0, 0, 1, cb, 0); }}\n')
    out = subprocess.run([GCC, "-Wall", "-Wno-unknown-pragmas", "-c", str(use), "-o", str(tmp_path / "use.o")],
                         capture_output=True, text=True)
    assert "argument 1 null where non-null expected" in out.stderr, out.stderr
    assert "argument 2 null" not in out.stderr and "argument 5 null" not in out.stderr, out.stderr


TARGET_TYPES = """module tt;
export public {
  constexpr if (__x86_64__) {
    typedef long tt_i64;
    typedef unsigned long tt_u64;
  } else {
    typedef long long tt_i64;
    typedef unsigned long long tt_u64;
  }
  typedef tt_i64 tt_least64;
  tt_i64 tt_get(tt_u64 x);
}
tt_i64 tt_get(tt_u64 x) { return cast<trunc(tt_i64)>(x); }
"""


def test_typedefs_for_each_target(tmp_path):
    """A type that is the target's (stdint's int64_t: long on x86_64, long long
    on ARM) in a `constexpr if`: this target's arm is declared and exported,
    and the C header gets every arm under #if, the declarations once."""
    inc = tmp_path / "inc"
    src = tmp_path / "tt.yc"
    src.write_text(TARGET_TYPES)
    r = subprocess.run([str(TCC), *INCLUDE_FLAGS, f"-fmodule-dir={tmp_path}", f"-fmodule-header={inc}",
                        "-c", str(src), "-o", str(tmp_path / "tt.o")], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    h = (inc / "tt.h").read_text()
    assert "#if __x86_64__\ntypedef long tt_i64;\ntypedef unsigned long tt_u64;\n#else\n" in h, h
    assert "typedef long long tt_i64;" in h and h.count("tt_i64;") == 2, h
    assert "typedef tt_i64 tt_least64;" in h
    # ARM's arm in a yasc importer: tt_i64 is long long
    use = tmp_path / "u.yc"
    use.write_text("import tt *;\n_Static_assert(sizeof(tt_i64) == 8, \"\");\n"
                   "long long f(void);\nlong long f(void) { long long *?p = nullptr; tt_i64 *?q = p; return q ? tt_get(1) : 0; }\n")
    r = subprocess.run([str(TCC), *INCLUDE_FLAGS, f"-fmodule-dir={tmp_path}", "-c", str(use), "-o",
                        str(tmp_path / "u.o")], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    gcc = shutil.which("gcc")
    if gcc:
        c = tmp_path / "c.c"
        c.write_text("#include <tt.h>\nlong *p; tt_i64 *q = 0; int g(void) { q = p; return (int)tt_get(1); }\n")
        r = subprocess.run([gcc, "-std=c99", "-Wall", "-Werror", "-pedantic", f"-I{inc}", "-fsyntax-only", str(c)],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr


CHARS = """module c;
export public {
  constexpr char REGTYPE = '0';
  constexpr char AREGTYPE = '\\0';
  constexpr char QUOTE = '\\'';
  constexpr char NL = '\\n';
  constexpr int INT_CHAR = 'A';
  constexpr char SUM = 'a' + 1;
  int c_use(void);
}
int c_use(void) { return REGTYPE + AREGTYPE + QUOTE + NL + INT_CHAR + SUM; }
"""


def test_constexpr_char_keeps_its_spelling(tmp_path):
    """a char constant's C header text is the character constant as written
    (`'0'`, not 48); an expression of them is its value"""
    text = _module(tmp_path, CHARS, name="c")
    for line in ("#define REGTYPE '0'", "#define AREGTYPE '\\0'", "#define QUOTE '\\''", "#define NL '\\n'",
                 "#define INT_CHAR 'A'", "#define SUM 98"):
        assert line + "\n" in text, (line, text)
    # the module's macro is the C header's text: both in one unit are one macro
    proc = _cc(tmp_path, "u", f'#include "{tmp_path}/inc/c.h"\nimport c;\nint f(void);\n'
                              "int f(void) { return REGTYPE + NL; }\n")
    assert proc.returncode == 0, proc.stderr


CIF_SAME_ARM = """module sa;
export public {
  constexpr if (__x86_64__) {
    constexpr long WIDE = 1L;
    constexpr long ALSO = WIDE;
    constexpr long NEXT = (ALSO + 1L);
  } else if (__arm__) {
    constexpr int WIDE = 40;
    constexpr int ALSO = WIDE;
    constexpr int NEXT = (ALSO + 1);
  } else {
    constexpr int WIDE = 3;
    constexpr int ALSO = WIDE;
    constexpr int NEXT = (ALSO + 1);
  }
  constexpr int AFTER = NEXT + 1;
}
"""


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
def test_constexpr_if_arm_names_its_own_constants(tmp_path):
    """this target's arm may name a constant it declared above, in any arm's
    place, and a later arm may declare the same names again"""
    text = _module(tmp_path, CIF_SAME_ARM, name="sa")
    assert "#define ALSO WIDE\n" in text, text
    assert text.count("#define NEXT (ALSO + 1)\n") == 2, text
    proc = _cc(tmp_path, "u", "import sa *;\nint f(void);\nint f(void) { return AFTER; }\n")
    assert proc.returncode == 0, proc.stderr
    assert _returns(tmp_path, "u") == 42
    # the taken arm first: the arms after it declare the names again
    first = CIF_SAME_ARM.replace("module sa;", "module fa;").replace("(__x86_64__)", "(__arm__)", 1).replace(
        "else if (__arm__)", "else if (__x86_64__)")
    _module(tmp_path, first, name="fa")


CIF_BASE = """module cb;
export public {
  typedef unsigned int cb_u32;
}
"""

CIF_ORDER = """module co;
export public {
  import cb: cb_u32;
  typedef cb_u32 co_word;
  constexpr if (__arm__) {
    constexpr int CO_N = 4;
    typedef co_word co_buf[CO_N];
  } else {
    constexpr int CO_N = 8;
    typedef cb_u32 co_buf[CO_N];
  }
  int co_first(co_buf b);
}
int co_first(co_buf b) { return cast<int(cb_u32)>(b[0]); }
"""

CIF_REEXPORT = """module cr;
export public {
  import co: cb_u32, co_word, CO_N, co_buf;
}
"""


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_constexpr_if_typedef_after_what_it_uses(tmp_path):
    """a `constexpr if` typedef naming a type the module declares or re-exports
    by a name list: its #if group goes with the declarations, after them, in
    the C-only arm; its constants stay with the c_header blocks above"""
    _module(tmp_path, CIF_BASE, name="cb")
    h = _module(tmp_path, CIF_ORDER, name="co")
    assert h.index("#ifdef __YASC__") < h.index("typedef unsigned int cb_u32;"), h
    assert h.index("typedef unsigned int cb_u32;") < h.index("typedef cb_u32 co_word;"), h
    # this target's arm is written as compiled (CO_N expanded), the others as written
    assert "typedef cb_u32 co_word;\n#if __arm__\ntypedef co_word co_buf[4];\n#else\n" \
           "typedef cb_u32 co_buf[CO_N];\n#endif\n" in h, h
    assert h.index("typedef co_word co_buf[4];") < h.index("int co_first("), h
    assert h.index("#define CO_N 4") < h.index("#ifdef __YASC__"), h
    # a name list re-exports the group (it declares co_buf)
    r = _module(tmp_path, CIF_REEXPORT, name="cr")
    assert "typedef co_word co_buf[4];" in r and "typedef cb_u32 co_buf[CO_N];" in r, r
    for name, wide in (("co", "co_word"), ("cr", "unsigned int")):
        c = tmp_path / (name + "_use.c")
        c.write_text(f"#include <{name}.h>\n_Static_assert(sizeof(co_buf) == sizeof({wide}) * CO_N, \"\");\n")
        out = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-Wno-unknown-pragmas", f"-I{tmp_path / 'inc'}",
                              "-fsyntax-only", str(c)], capture_output=True, text=True)
        assert out.returncode == 0, (name, out.stderr)
    # yasc importers get ARM's arm from the interface
    proc = _cc(tmp_path, "u", "import co *;\n_Static_assert(sizeof(co_buf) == 16, \"\");\n"
                              "int f(void);\nint f(void) { co_buf b = {1}; return co_first(b); }\n")
    assert proc.returncode == 0, proc.stderr
