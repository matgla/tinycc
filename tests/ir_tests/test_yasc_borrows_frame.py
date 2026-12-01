"""yasc `borrows(frame)`: a view result in the caller's frame (alloca's memory).

- The memory is the caller's until it returns: returning it, keeping it in a
  variable that is returned, storing it in a global or through a parameter
  are the errors a local array's address gets (-Wreturn-local-addr,
  -Wdangling-pointer).  alloca / __builtin_alloca itself counts the same, in
  yasc and in C.
- borrows(frame) alone is writable, as a local array is (other view results
  are read-only unless `inout`).
- No function with a body has such a result (it would be its own frame): only
  a builtin, through an alias.
- A parameter called `frame` is borrows(frame)'s source, not the frame.
docs/checks.md, "borrows(frame)".
"""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

HEAD = """#include <stddef.h>
alias void *borrows(frame) stack(size_t size) = __builtin_alloca;
void *borrows(frame) stack2(size_t size);
char *borrows(static) g;
"""


def _cc(tmp_path, body, *flags, ext=".yc"):
    src = tmp_path / ("t" + ext)
    src.write_text(body)
    return subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", "-Wno-alloca", *flags, str(src), "-o",
                           str(tmp_path / "t.o")], capture_output=True, text=True)


def _errors(proc):
    return [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]


def _ok(proc):
    assert proc.returncode == 0 and not _errors(proc), proc.stderr


@pytest.mark.parametrize("body, message", [
    ("char *borrows(static) f(size_t n);\nchar *borrows(static) f(size_t n) { return stack(n); }\n",
     "'f' returns the address of a local variable"),
    ("char *borrows(static) f(size_t n);\nchar *borrows(static) f(size_t n) { return __builtin_alloca(n); }\n",
     "'f' returns the address of a local variable"),
    ("char *borrows(static) f(size_t n);\n"
     "char *borrows(static) f(size_t n) { char *p = stack(n); p[0] = 1; return p; }\n",
     "'f' may return the address of a local variable (held in 'p')"),
    ("void f(size_t n);\nvoid f(size_t n) { g = stack(n); }\n",
     "the address of a local variable is stored in global 'g', which outlives 'f'"),
    ("void f(out char *borrows(static) *r, size_t n);\nvoid f(out char *borrows(static) *r, size_t n) { *r = stack(n); }\n",
     "the address of a local variable is stored through 'r', which outlives 'f'"),
    # a declared borrows(frame) function: its call's result
    ("char *borrows(static) f(void);\nchar *borrows(static) f(void) { return stack2(4); }\n",
     "'f' returns the address of a local variable (through the result of 'stack2')"),
])
def test_frame_memory_does_not_leave_the_caller(tmp_path, body, message):
    assert message in _errors(_cc(tmp_path, HEAD + body))


def test_frame_memory_used_in_the_caller(tmp_path):
    body = HEAD + """int f(size_t n);
int f(size_t n) {
  char *p = stack(n);
  char *q = stack2(n);
  p[0] = 1; /* writable: borrows(frame) alone is not read-only */
  q[0] = 2;
  return p[0] + q[0];
}
"""
    _ok(_cc(tmp_path, body))


def test_c_alloca_is_a_frame_address(tmp_path):
    body = "char *g;\nchar *f1(unsigned n) { return __builtin_alloca(n); }\n" \
           "char *f2(unsigned n) { char *p = __builtin_alloca(n); return p; }\n" \
           "void f3(unsigned n) { g = __builtin_alloca(n); }\n"
    proc = _cc(tmp_path, body, "-ccompat", "-Wall", "-Wdangling-pointer", ext=".c")
    assert "'f1' returns the address of a local variable" in proc.stderr
    assert "'f2' may return the address of a local variable (held in 'p')" in proc.stderr
    assert "stored in global 'g', which outlives 'f3'" in proc.stderr


def test_no_body_returns_frame_memory(tmp_path):
    body = "#include <stddef.h>\nvoid *borrows(frame) f(size_t n) { unused(n); return nullptr; }\n"
    assert "only a builtin (alloca) gives that" in _errors(_cc(tmp_path, body))[0]


def test_a_parameter_called_frame_is_the_source(tmp_path):
    body = """#include <stddef.h>
char *borrows(frame) pick(char *frame, size_t n);
char *borrows(s) h(char *s);
char *borrows(s) h(char *s) { return pick(s, 1); }
"""
    _ok(_cc(tmp_path, body))


def test_the_type_says_borrows_frame(tmp_path):
    body = "#include <stddef.h>\nalias long *borrows(frame) st(size_t n) = __builtin_alloca;\n"
    assert "'extern long *borrows(frame) (unsigned int)'" in _errors(_cc(tmp_path, body))[0]
