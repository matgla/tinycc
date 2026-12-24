"""A saved inline body whose locals have a module's typedef (`size_t`) is inlined.

The walk that tells declarations in a saved body read `sym_identifier` itself.
A name a yasc module brought in is not there (only sym_find finds it), so
`size_t i` was no declaration and every call of the body stayed a call.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

TCC = Path(__file__).parent.parent.parent / "armv8m-tcc"
NM = shutil.which("arm-none-eabi-nm")

pytestmark = pytest.mark.skipif(not TCC.exists() or NM is None, reason="needs armv8m-tcc and arm-none-eabi-nm")

INCLUDE = "#include <stddef.h>\n"
IMPORT = "import stddef: size_t;\n"

LOOP = """int use(int);
static inline bool any(char c, const char *s, unsigned n)
{ for (size_t i = 0; i < n; ++i) { if (s[i] == c) return true; } return false; }
int f(const char *p, int n, const char *s, unsigned m)
{ int r = 0; for (int i = 0; i < n; i++) if (any(p[i], s, m)) r += use(i); return r; }
"""
STATEMENT = LOOP.replace("for (size_t i = 0;", "size_t i = 0; for (;")
CONST = LOOP.replace("{ for (size_t i = 0;", "{ const size_t e = n; for (size_t i = 0;").replace("i < n; ++i", "i < e; ++i")
SLICE = """int use(int);
static inline bool any(char c, []const char s)
{ for (size_t i = 0; i < s.len; ++i) { if (s[i] == c) return true; } return false; }
int f(const char *p, int n, []const char s)
{ int r = 0; for (int i = 0; i < n; i++) if (any(p[i], s)) r += use(i); return r; }
"""
# the caller has a local of the body's name, and one of the typedef's name
CALLER_LOCAL = LOOP.replace("int r = 0; for (int i = 0; i < n; i++)", "int r = 0; for (size_t i = 0; i < 8; i++)")


def _symbols(tmp_path, body, opt):
    src = tmp_path / "t.yc"
    src.write_text(body)
    obj = tmp_path / "t.o"
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, opt, "-c", str(src), "-o", str(obj)], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    out = subprocess.run([NM, str(obj)], capture_output=True, text=True, check=True).stdout
    return {line.split()[-1] for line in out.splitlines()}


@pytest.mark.parametrize("head", [INCLUDE, IMPORT], ids=["include", "import"])
@pytest.mark.parametrize("body", [LOOP, STATEMENT, CONST, SLICE, CALLER_LOCAL], ids=["loop", "statement", "const", "slice", "caller"])
def test_body_is_inlined(tmp_path, head, body):
    # -O2: -O1 inlines no body with a loop, whatever its types
    syms = _symbols(tmp_path, head + body, "-O2")
    assert "f" in syms and "any" not in syms


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2"])
def test_parameter_hides_the_typedef(tmp_path, opt):
    """`size_t * b;` in the body is a product there, not a declaration."""
    body = """int g;
static inline int mul(int size_t, int b) { size_t * b; g = size_t * b; return g + size_t; }
int f(int a) { int b = 3; return mul(a, b + 1) + b; }
"""
    assert "f" in _symbols(tmp_path, INCLUDE + body, opt)


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2"])
def test_caller_local_named_as_the_typedef(tmp_path, opt):
    """The caller's own `size_t` must not become the body's type."""
    body = LOOP + "int h(char size_t, const char *s, unsigned m) { return any(size_t, s, m) ? size_t : 0; }\n"
    assert "h" in _symbols(tmp_path, INCLUDE + body, opt)
