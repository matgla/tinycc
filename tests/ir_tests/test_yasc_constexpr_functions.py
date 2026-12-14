"""The yasc forms that replaced libc's remaining c_header macros:

- `constexpr int WEXITSTATUS(int s) { return (s & 0xff00) >> 8; }`: a constexpr
  function.  A call reads as the body with the arguments converted to the
  parameters' types, so it is a constant expression when they are constants.
  An argument with side effects whose parameter is used more than once is an
  error.  The C header gets `#define WEXITSTATUS(s) (((s) & 0xff00) >> 8)`;
  integer conversions there are C's own (`(x) + 0ULL`), so `#if` reads it.
- `constexpr if` reads its condition as `#if` does: `defined(X)`, and a name
  that names nothing is 0.  Its arms may hold word aliases; an arm that is not
  this target's only writes its text.
- Aggregate constants (`= {{0}}`), address constants (`= &obj`), and integer
  constants spelled with other constants' or enumerators' names.

docs/yasc_modules.md, "Constants" and "Constexpr functions".
"""

import shutil
import struct
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")
OBJDUMP = shutil.which("arm-none-eabi-objdump")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, name, body, *flags):
    src = tmp_path / (name + ".yc")
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path / 'ifc'}", *flags,
         str(src), "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


def _data(obj):
    out = subprocess.run([OBJDUMP, "-s", "-j", ".data", str(obj)], capture_output=True, text=True,
                         check=True).stdout
    words = []
    for line in out.splitlines()[4:]:
        parts = line.split()
        words += [w for w in parts[1:5] if len(w) <= 8 and all(c in "0123456789abcdef" for c in w)]
    return bytes.fromhex("".join(words))


MODULE = """module w;
export public {
  constexpr int S_IFMT = 0170000;
  constexpr int S_IFDIR = 0040000;
  constexpr int WEXITSTATUS(int s) { return (s & 0xff00) >> 8; }
  constexpr int WTERMSIG(int s) { return s & 0x7f; }
  constexpr int WIFEXITED(int s) { return WTERMSIG(s) == 0; }
  constexpr int S_ISDIR(unsigned m) { return (m & S_IFMT) == S_IFDIR; }
  constexpr int ELF32_ST_BIND(unsigned char val) { return val >> 4; }
  constexpr int TWICE(int v) { return v + v; }
  constexpr if (__x86_64__) {
    constexpr unsigned long UINT64_C(unsigned long c) { return c; }
  } else {
    constexpr unsigned long long UINT64_C(unsigned long long c) { return c; }
  }
  constexpr if (!__cplusplus && (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L)) {
    alias thread_local = _Thread_local;
  }
  constexpr if (defined(__CHAR_UNSIGNED__)) {
    constexpr int CMIN = 0;
  } else {
    constexpr int CMIN = (-127 - 1);
  }
  struct lock { struct { int v; } s; };
  constexpr struct lock LOCK_INIT = {{0}};
  constexpr void *NOWHERE = nullptr;
  enum { e_one = 1 };
  constexpr int ALSO_ONE = e_one;
  constexpr int EAGAIN = 11;
  constexpr int EWOULDBLOCK = EAGAIN;
  constexpr unsigned long long ALL = 0xffffffffffffffffULL;
  const int obj;
  constexpr const int *OBJ_ADDR = &obj;
}
const int obj = 3;
"""


def _module(tmp_path):
    proc = _cc(tmp_path, "w", MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / "w.h").read_text()


def test_header_text(tmp_path):
    text = _module(tmp_path)
    for line in [
        "#define WEXITSTATUS(s) (((s) & 0xff00) >> 8)",
        "#define WIFEXITED(s) (WTERMSIG((s)) == 0)",
        "#define S_ISDIR(m) ((((m) + 0U) & S_IFMT) == S_IFDIR)",
        "#define ELF32_ST_BIND(val) (((unsigned char)(val)) >> 4)",
        "#define UINT64_C(c) ((c) + 0UL)",   # the x86_64 arm, as written
        "#define UINT64_C(c) ((c) + 0ULL)",  # this target's
        "#define thread_local _Thread_local",
        "#if defined ( __CHAR_UNSIGNED__ )",
        "#define LOCK_INIT {{0}}",
        "#define NOWHERE ((void *)0)",        # constexpr adds no const to the pointee
        "#define ALSO_ONE e_one",
        "#define EWOULDBLOCK EAGAIN",
        "#define ALL 0xffffffffffffffffULL",
        "#define OBJ_ADDR (&obj)",
    ]:
        assert line + "\n" in text, line
    assert "constexpr" not in text.split("#pragma tcc")[0].replace("constexpr constants", "")


@pytest.mark.skipif(not GCC, reason="needs gcc")
def test_header_serves_gcc_and_if(tmp_path):
    _module(tmp_path)
    src = tmp_path / "g.c"
    src.write_text('#include "w.h"\n'
                   "#if UINT64_C(1) << 40 && WEXITSTATUS(0x200) == 2 && WIFEXITED(0x100)\n"
                   "int ok;\n"
                   "#else\n"
                   "#error the macros do not read in #if\n"
                   "#endif\n"
                   "thread_local int t;\n"
                   "struct lock l = LOCK_INIT;\n"
                   "int z(void) { return ELF32_ST_BIND(0x1234) + S_ISDIR(0040000) + *OBJ_ADDR + CMIN; }\n")
    proc = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}", str(src)],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.skipif(not OBJDUMP, reason="needs arm-none-eabi-objdump")
def test_calls_fold_to_constants(tmp_path):
    _module(tmp_path)
    proc = _cc(tmp_path, "u", "import w *;\n"
               "int a = WEXITSTATUS(0x1200);\n"
               "int b = WIFEXITED(0x100);\n"
               "int c = S_ISDIR(0040755);\n"
               "unsigned long long d = UINT64_C(1) << 40;\n"
               "int arr[TWICE(3)];\n"
               "int f(int st) { switch (st) { case WEXITSTATUS(0x300): return 1; } return WIFEXITED(st); }\n"
               "struct lock l = LOCK_INIT;\n")
    assert proc.returncode == 0, proc.stderr
    data = _data(tmp_path / "u.o")
    assert struct.unpack_from("<iii", data, 0) == (0x12, 1, 1)
    assert struct.unpack_from("<Q", data, 16) == (1 << 40,)


def test_qualified_call(tmp_path):
    _module(tmp_path)
    proc = _cc(tmp_path, "q", "import w;\nint h = w.WEXITSTATUS(0x500) + w.TWICE(2);\n")
    assert proc.returncode == 0, proc.stderr


def test_argument_with_side_effects_twice(tmp_path):
    _module(tmp_path)
    once = _cc(tmp_path, "o", "import w *;\nint g(int x) { return WIFEXITED(x++); }\n")
    assert once.returncode == 0, once.stderr  # its parameter is used once
    twice = _cc(tmp_path, "t", "import w *;\nint g(int x) { return TWICE(x++); }\n")
    assert "is evaluated 2 times" in _error(twice)
    nested = _cc(tmp_path, "n", "import w *;\nint g(int x) { return TWICE(WEXITSTATUS(x)); }\n")
    assert nested.returncode == 0, nested.stderr  # a constexpr function's call has no effects


@pytest.mark.parametrize(
    "body, message",
    [
        ("constexpr int f(int x) { int y = x; return y; }", "its body is one 'return EXPR;'"),
        ("constexpr int f(int x) { return x; x; }", "nothing after it"),
        ("constexpr void f(int x) { return x; }", "returns a value"),
        ("constexpr int f(int x, ...) { return x; }", "no variable arguments"),
        ("int g(int);\nconstexpr int f(int x) { return g(x); }\nint k = f(1);", "not constant"),
    ],
)
def test_errors(tmp_path, body, message):
    proc = _cc(tmp_path, "e", body + "\n")
    if message == "not constant":
        assert proc.returncode != 0
        return
    assert message in _error(proc)


def test_header_name_must_be_c(tmp_path):
    """A name the C macro cannot read (a static function) is an error at the export."""
    proc = _cc(tmp_path, "c", "module c;\nexport public {\n  int helper(int);\n"
               "  constexpr int f(int x) { return helper(x); }\n}\nint helper(int x) { return x; }\n",
               f"-fmodule-header={tmp_path / 'inc'}")
    assert "no name its C macro can read" in _error(proc)


def test_constexpr_if_defined_and_unknown_names(tmp_path):
    proc = _cc(tmp_path, "d", "constexpr if (defined(__arm__) && !NOT_A_MACRO) {\n  constexpr int K = 1;\n"
               "} else {\n  constexpr int K = 2;\n}\nint k[K == 1 ? 1 : -1];\n")
    assert proc.returncode == 0, proc.stderr


def test_other_arm_is_text_only(tmp_path):
    """The other target's arm may name what this target lacks."""
    proc = _cc(tmp_path, "x", "module x;\nexport public {\n"
               "  constexpr if (defined(__WCHAR_MAX__)) {\n    constexpr int WMAX = __WCHAR_MAX__;\n"
               "  } else {\n    constexpr int WMAX = 2147483647;\n  }\n}\n",
               f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    text = (tmp_path / "inc" / "x.h").read_text()
    assert "#define WMAX __WCHAR_MAX__\n" in text
