"""yasc `literal` parameters of constexpr functions, and constexpr function
calls in a yasc `#if`:

- `constexpr unsigned long long UINT64_C(literal unsigned long long c) { return c; }`:
  the argument is an unsuffixed integer literal (C23 7.22.4.1), maybe after a
  sign, read as a literal of the parameter's type -- 18446744073709551615 fits
  and does not warn, a suffix or a value too wide for the type is an error.
  The C header pastes the suffix: `#define UINT64_C(c) c ## ULL`.
- `literal` on a function that is not constexpr, or on a type narrower than
  int, is an error.
- `#if UINT64_C(1) << 40` in yasc code calls the function, as C's `#if`
  expands the macro.

docs/yasc_modules.md, "Constexpr functions".
"""

import shutil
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


def _data(tmp_path, name):
    out = subprocess.run([OBJDUMP, "-s", "-j", ".data", str(tmp_path / (name + ".o"))], capture_output=True,
                         text=True, check=True).stdout
    words = []
    for line in out.splitlines()[4:]:
        parts = line.split()
        words += [w for w in parts[1:5] if len(w) <= 8 and all(c in "0123456789abcdef" for c in w)]
    return bytes.fromhex("".join(words))


MODULE = """module lit;
export public {
  constexpr int INT8_C(literal int c) { return c; }
  constexpr unsigned UINT32_C(literal unsigned c) { return c; }
  constexpr long long INT64_C(literal long long c) { return c; }
  constexpr unsigned long long UINT64_C(literal unsigned long long c) { return c; }
  constexpr unsigned long long TWICE64(literal unsigned long long c) { return c * 2; }
  constexpr if (__x86_64__) {
    constexpr unsigned long ULONG_C(literal unsigned long c) { return c; }
  } else {
    constexpr unsigned long ULONG_C(literal unsigned long c) { return c; }
  }
}
"""


def _module(tmp_path):
    proc = _cc(tmp_path, "lit", MODULE, f"-fmodule-header={tmp_path / 'inc'}", "-O1")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / "lit.h").read_text()


def test_header_pastes_the_suffix(tmp_path):
    text = _module(tmp_path)
    for line in ("#define INT8_C(c) c\n", "#define UINT32_C(c) c ## U\n", "#define INT64_C(c) c ## LL\n",
                 "#define UINT64_C(c) c ## ULL\n", "#define TWICE64(c) ((c ## ULL * 2) + 0ULL)\n",
                 "#define ULONG_C(c) c ## UL\n"):
        assert line in text, text


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_header_serves_gcc(tmp_path):
    _module(tmp_path)
    src = tmp_path / "g.c"
    src.write_text("#include <lit.h>\n"
                   "#if UINT64_C(18446744073709551615) != 0xffffffffffffffffULL || INT64_C(-1) >= 0\n"
                   "#error pasted\n#endif\n"
                   "_Static_assert(_Generic(UINT32_C(1), unsigned: 1, default: 0), \"u32\");\n"
                   "unsigned long long x = UINT64_C(18446744073709551615);\n")
    proc = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-I", str(tmp_path / "inc"), "-c", str(src), "-o",
                           str(tmp_path / "g.o")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


USE = """import lit *;
unsigned long long big = UINT64_C(18446744073709551615);
long long neg = INT64_C(-9223372036854775807);
unsigned u = UINT32_C(0xffffffff);
unsigned long long tw = TWICE64(3);
int small = INT8_C(-1);
int types = _Generic(UINT32_C(1), unsigned: 1, default: 0) + _Generic(INT64_C(1), long long: 2, default: 0);
int f(void) { return INT8_C(+1); }
#if UINT64_C(1) << 40 != 0x10000000000 || INT64_C(-1) >= 0 || !UINT32_C(5)
#error "#if"
#endif
"""


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
@pytest.mark.parametrize("opt", ["-O0", "-O1"])
def test_calls(tmp_path, opt):
    _module(tmp_path)
    proc = _cc(tmp_path, "u", USE, opt, "-Wall", "-Werror")
    assert proc.returncode == 0, proc.stderr
    data = _data(tmp_path, "u")
    assert data[0:8] == b"\xff" * 8
    assert data[8:16] == b"\x01" + bytes(6) + b"\x80"
    assert data[16:20] == b"\xff" * 4
    assert data[24:32] == (6).to_bytes(8, "little")
    assert data[32:36] == b"\xff" * 4
    assert data[36:40] == (3).to_bytes(4, "little")


@pytest.mark.parametrize("call, message", [
    ("UINT64_C(5ULL)", "without a suffix"),
    ("UINT64_C(5u)", "without a suffix"),
    ("UINT32_C(4294967296)", "does not fit"),
    ("INT8_C(2147483648)", "does not fit"),
    ("INT64_C(9223372036854775808)", "does not fit"),
    ("INT64_C(-9223372036854775808)", "does not fit"),
    ("UINT64_C(x)", "an integer literal"),
    ("UINT64_C(1 + 2)", "an integer literal"),
    ("UINT64_C((5))", "an integer literal"),
    ("UINT64_C(1.0)", "an integer literal"),
    ("UINT64_C('a')", "an integer literal"),
])
def test_argument_errors(tmp_path, call, message):
    _module(tmp_path)
    proc = _cc(tmp_path, "u", "import lit *;\nint x = 1;\nunsigned long long f(void) { return %s; }\n" % call, "-O1")
    assert message in _error(proc)


@pytest.mark.parametrize("body, message", [
    ("#pragma yasc\nint f(literal int c);\n", "only a constexpr function's parameter"),
    ("#pragma yasc\nconstexpr short S(literal short c) { return c; }\n", "int's rank or more"),
    ("#pragma yasc\nconstexpr unsigned char U(literal unsigned char c) { return c; }\n", "int's rank or more"),
])
def test_declaration_errors(tmp_path, body, message):
    assert message in _error(_cc(tmp_path, "d", body))


def test_literal_is_a_name_elsewhere(tmp_path):
    proc = _cc(tmp_path, "n", "#pragma yasc\nint f(int literal);\nint f(int literal) { return literal; }\n"
                              "constexpr int g(int c) { return c; }\nint literal_ok(void) { int literal = 2; return literal; }\n")
    assert proc.returncode == 0, proc.stderr


def test_if_calls_plain_constexpr_functions(tmp_path):
    proc = _cc(tmp_path, "p", "#pragma yasc\nconstexpr int W(int s) { return (s & 0xff00) >> 8; }\n"
                              "#if W(0x200) != 2\n#error W\n#endif\nint v = W(0x300);\n")
    assert proc.returncode == 0, proc.stderr
