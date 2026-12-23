"""An error inside a defer body leaves no compound scope open.

The replay of the body (core/recover.c RECOVER_INLINE) entered `{` with
local_scope + 1 and the longjmp skipped the matching decrement, so the rest of
the file was parsed as if inside a block: `struct R {...};` after the function
was "a function definition expected", and `void g(void) {}` was "might return
no value".
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def errors(tcc, tmp_path, source, *flags):
    src = tmp_path / "r.c"
    src.write_text(source)
    r = subprocess.run([tcc, "-ccompat", "-c", "-Wno-missing-prototypes", "-o", str(tmp_path / "r.o"), *flags, str(src)],
                       capture_output=True, text=True)
    return [l.split("r.c:", 1)[1] for l in r.stderr.splitlines() if "error: " in l]


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_defer_error_then_declarations(tcc, tmp_path, opt):
    e = errors(tcc, tmp_path, """#pragma yasc
void f(int x) {
  if (x) {
    defer {
      int a = undef_var;
    }
  }
}
struct R { int x; };
int after(void) { struct R r; r.x = 1; return r.x; }
""", opt)
    assert len(e) == 1 and "'undef_var' undeclared" in e[0], e


@pytest.mark.parametrize("opt", ["-O0", "-O1"])
def test_defer_error_then_void_function(tcc, tmp_path, opt):
    e = errors(tcc, tmp_path, """#pragma yasc
void f(void) {
  defer {
    int a = undef_var;
  }
}
void g(void) {}
int h(void) { return 1; }
""", opt)
    assert len(e) == 1 and "'undef_var' undeclared" in e[0], e
