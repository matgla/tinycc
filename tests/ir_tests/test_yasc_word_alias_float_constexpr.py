"""The yasc forms that replaced complex.h's macros (libs/libc/complex.yc):

- `alias complex = _Complex;`: a word alias, another spelling of a C keyword.
  It follows the namespace like other aliases; the C header gets
  `#define complex _Complex`.
- `constexpr float _Complex I = _Complex_I;`: floating and complex constants.
  The value's type must be the declared one, and the macro and the C header
  keep the source spelling (numbers, operators, constexpr names).
- `alias double _Complex CMPLX(double x, double y) = __builtin_complex(x, y);`:
  the alias converts the arguments of an undeclared builtin to its parameter
  types, as a call would.  The C header writes the casts.

docs/yasc_modules.md, "Constants" and "Aliases".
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
    """The bytes of OBJ's .data, in order."""
    out = subprocess.run([OBJDUMP, "-s", "-j", ".data", str(obj)], capture_output=True, text=True,
                         check=True).stdout
    words = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) > 1 and all(len(w) <= 8 for w in parts[1:5]):
            try:
                int(parts[0], 16)
            except ValueError:
                continue
            words += [w for w in parts[1:5] if all(c in "0123456789abcdef" for c in w)]
    return bytes.fromhex("".join(words))


MODULE = """module cx;
export public {
  alias complex = _Complex;
  constexpr float _Complex _Complex_I = (0.0f + 1.0fi);
  constexpr float _Complex I = _Complex_I;
  constexpr double HALF = 0.5;
  constexpr float SMALL = -1.5e-3f;
  alias double _Complex CMPLX(double x, double y) = __builtin_complex(x, y);
  alias float _Complex CMPLXF(float x, float y) = __builtin_complex(x, y);
  double complex cx_id(double complex z);
}
double complex cx_id(double complex z) { return z; }
"""


def _module(tmp_path):
    proc = _cc(tmp_path, "cx", MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / "cx.h").read_text()


def test_header_text(tmp_path):
    text = _module(tmp_path)
    assert "#define complex _Complex\n" in text
    assert "#define _Complex_I (0.0f + 1.0fi)\n" in text
    # a name stays the name (C: I expands to _Complex_I)
    assert "#define I _Complex_I\n" in text
    assert "#define HALF 0.5\n" in text
    assert "#define SMALL -1.5e-3f\n" in text
    assert "#define CMPLX(x, y) __builtin_complex((double)(x), (double)(y))\n" in text
    assert "#define CMPLXF(x, y) __builtin_complex((float)(x), (float)(y))\n" in text
    assert "alias" not in text


@pytest.mark.skipif(not GCC, reason="needs gcc")
def test_header_serves_gcc(tmp_path):
    _module(tmp_path)
    src = tmp_path / "g.c"
    src.write_text('#include "cx.h"\n'
                   "static double complex a = CMPLX(1, 2);\n"
                   "static float complex b = CMPLXF(3, 4) + 2 * I;\n"
                   "double h = HALF;\n"
                   "double complex f(double complex z) { return cx_id(z); }\n"
                   "double complex g(void) { return a + b; }\n")
    proc = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}", str(src)],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.skipif(not OBJDUMP, reason="needs arm-none-eabi-objdump")
def test_importer_static_values(tmp_path):
    """CMPLX with int arguments in a static initializer; 2 * I; HALF."""
    _module(tmp_path)
    proc = _cc(tmp_path, "use", "import cx *;\n"
               "double complex a = CMPLX(1, 2);\n"
               "float complex b = 2.0f * I;\n"
               "double h = HALF;\n")
    assert proc.returncode == 0, proc.stderr
    import struct
    data = _data(tmp_path / "use.o")
    assert struct.unpack_from("<dd", data, 0) == (1.0, 2.0)
    assert struct.unpack_from("<ff", data, 16) == (0.0, 2.0)
    assert struct.unpack_from("<d", data, 24) == (0.5,)


def test_word_alias_follows_the_namespace(tmp_path):
    _module(tmp_path)
    qualified = _cc(tmp_path, "q", "import cx;\n"
                    "double cx.complex q(double cx.complex z) { return cx.cx_id(z) + cx.I; }\n")
    assert qualified.returncode == 0, qualified.stderr
    star = _cc(tmp_path, "s", "import cx *;\nint n = sizeof(double complex);\ncomplex float k;\n")
    assert star.returncode == 0, star.stderr
    listed = _cc(tmp_path, "l", "import cx: complex;\ndouble complex z;\n")
    assert listed.returncode == 0, listed.stderr
    # plain `complex` is not imported by a qualified import
    plain = _cc(tmp_path, "p", "import cx;\ndouble complex z;\n")
    assert plain.returncode != 0


def test_word_alias_in_its_module(tmp_path):
    proc = _cc(tmp_path, "w", "alias boolean = _Bool;\nboolean flag = 1;\nint n = sizeof(boolean);\n")
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize(
    "body, message",
    [
        ("alias foo = bar;", "names a C keyword"),
        ("alias foo = _Complex bar;", "the target is declaration words"),
        ("constexpr double X = 1.0f;", "its value is a 'float', not 'double'"),
        ("constexpr double X = __builtin_inf();", "is not a 'constexpr' constant"),
        ("constexpr _Complex int X = 1;", "a complex constant is a floating one"),
        ("double _Complex x = __builtin_complex(1, 2.0);", "two real floating operands"),
        ("double _Complex x = __builtin_complex(1.0f, 2.0);", "both operands have one type"),
    ],
)
def test_errors(tmp_path, body, message):
    assert message in _error(_cc(tmp_path, "e", body + "\n"))


def test_auto_alias_converts_nothing(tmp_path):
    """`auto` parameters leave the arguments to the builtin: int is an error there."""
    proc = _cc(tmp_path, "a", "alias double _Complex mk(auto x, auto y) = __builtin_complex(x, y);\n"
               "double _Complex z = mk(1, 2);\n")
    assert "two real floating operands" in _error(proc)
