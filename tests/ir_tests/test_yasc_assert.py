"""yasc @assert(EXPR) and `alias void NAME(bool e) = @assert;`: C's assert
as a builtin (builtin/misc.c at_assert).

- A failure calls __assert_fail(expr, file, line, func), expr EXPR's text as
  written (macros unexpanded, as C's #__VA_ARGS__).
- With NDEBUG defined where @assert is written, EXPR is checked but not
  evaluated.  At -O1 and up a function body is parsed after the rest of the
  file, so the text and NDEBUG travel with its saved tokens.
- The module's C header gets C's assert macro after the include guard, for C
  callers only (yasc importers call the alias).
The run-time behaviour is in yasc_assert.c (test_qemu.py, every -O level).
docs/yasc_modules.md "Aliases", docs/yasc_cheatsheet.md.
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")
OBJDUMP = shutil.which("arm-none-eabi-objdump")

pytestmark = pytest.mark.skipif(not TCC.exists() or not OBJDUMP, reason="needs armv8m-tcc and objdump")

OPTS = ["-O0", "-O1", "-O2", "-Os"]


def _cc(tmp_path, name, body, *flags, ext=".yc"):
    src = tmp_path / (name + ext)
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, f"-I{tmp_path / 'inc'}", "-c", f"-fmodule-dir={tmp_path / 'ifc'}", *flags,
         str(src), "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _ok(proc):
    assert proc.returncode == 0, proc.stderr
    return proc


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


def _undefined(obj):
    out = subprocess.run([OBJDUMP, "-t", str(obj)], capture_output=True, text=True, check=True).stdout
    return {line.split()[-1] for line in out.splitlines() if "*UND*" in line}


def _has_string(obj, text):
    return text.encode() + b"\0" in obj.read_bytes()


MODULE = """module m;
export public {
  @noreturn void __assert_fail(char *expr, char *file, unsigned int line, char *?func);
  alias void assert(bool e) = @assert;
}
@noreturn void __assert_fail(char *expr, char *file, unsigned int line, char *?func) {
  unused(expr, file, line, func);
  for (;;) {}
}
"""


def _module(tmp_path):
    _ok(_cc(tmp_path, "m", MODULE, f"-fmodule-header={tmp_path / 'inc'}"))
    return tmp_path / "inc" / "m.h"


@pytest.mark.parametrize("opt", OPTS)
def test_failure_calls_assert_fail_with_the_text_as_written(tmp_path, opt):
    body = """#define LIMIT 4
int f(int n) { @assert(n < LIMIT &&
                       n >= 0x0); return n; }
"""
    _ok(_cc(tmp_path, "a", body, opt))
    assert "__assert_fail" in _undefined(tmp_path / "a.o")
    assert _has_string(tmp_path / "a.o", "n < LIMIT && n >= 0x0")


@pytest.mark.parametrize("opt", OPTS)
def test_ndebug_where_it_is_written(tmp_path, opt):
    # f is compiled after the whole file at -O1 and up: NDEBUG went away by then
    body = """extern int count(void);
#define NDEBUG
void f(void) { @assert(count() > 1); }
#undef NDEBUG
"""
    _ok(_cc(tmp_path, "a", body, opt))
    assert not {"__assert_fail", "count"} & _undefined(tmp_path / "a.o")


@pytest.mark.parametrize("opt", OPTS)
def test_ndebug_defined_later_changes_nothing(tmp_path, opt):
    body = """void f(int n) { @assert(n > 1); }
#define NDEBUG
"""
    _ok(_cc(tmp_path, "a", body, opt))
    assert "__assert_fail" in _undefined(tmp_path / "a.o")


def test_ndebug_still_checks_the_operand(tmp_path):
    body = """#define NDEBUG
void f(void) { @assert(nope > 1); }
"""
    assert "nope" in _error(_cc(tmp_path, "a", body))


@pytest.mark.parametrize("opt", OPTS)
def test_assert_narrows_a_maybe_null_pointer(tmp_path, opt):
    _ok(_cc(tmp_path, "a", "int f(int *?p) { @assert(p != nullptr); return *p; }\n", opt))


def test_empty_operand(tmp_path):
    assert "@assert needs an expression" in _error(_cc(tmp_path, "a", "void f(void) { @assert(); }\n"))


def test_header_gets_c_assert_after_the_guard(tmp_path):
    text = _module(tmp_path).read_text()
    guard_end = text.index("#endif\n\n#ifndef __YASC__")
    tail = text[guard_end:]
    assert "#undef assert\n#ifdef NDEBUG\n#define assert(...) ((void)0)\n" in tail
    assert ("#define assert(...) ((__VA_ARGS__) ? (void)0 : "
            "__assert_fail(#__VA_ARGS__, __FILE__, __LINE__, __func__))\n") in tail
    assert "#define assert(e)" not in text and "alias" not in text


@pytest.mark.skipif(not GCC, reason="needs gcc")
def test_header_serves_another_compiler(tmp_path):
    _module(tmp_path)
    src = tmp_path / "c.c"
    src.write_text("""#include <m.h>
int f(int *p) { assert(p != 0); return *p; }
#define NDEBUG
#include <m.h>
int g(int *p) { assert(p != 0); return *p; }
""")
    subprocess.run([GCC, "-Wall", "-Werror", f"-I{tmp_path / 'inc'}", "-c", str(src), "-o", str(tmp_path / "c.o")],
                   check=True)


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("use", [
    "import m *;\nint f(int *?p) { assert(p != nullptr); return *p; }\n",
    "import m;\nint f(int *?p) { m.assert(p != nullptr); return *p; }\n",
    "import m as c;\nint f(int *?p) { c.assert(p != nullptr); return *p; }\n",
    "#include <m.h>\nint f(int *?p) { assert(p != nullptr); return *p; }\n",
], ids=["star", "qualified", "as", "include"])
def test_importer_calls_the_alias(tmp_path, use, opt):
    _module(tmp_path)
    _ok(_cc(tmp_path, "u", use, opt))
    assert "__assert_fail" in _undefined(tmp_path / "u.o")


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
def test_importer_ndebug(tmp_path, opt):
    _module(tmp_path)
    _ok(_cc(tmp_path, "u", "import m *;\n#define NDEBUG\nvoid f(int n) { assert(n > 2); }\n", opt))
    assert "__assert_fail" not in _undefined(tmp_path / "u.o")


@pytest.mark.parametrize("body,message", [
    ("alias void chk(int a, int b) = @assert;", "(void, one parameter)"),
    ("alias int chk(int a) = @assert;", "(void, one parameter)"),
    ("alias void chk(int a) = @min;", "no builtin an alias can name"),
    ("alias void chk(int a) = @assert(a);", "write '= @assert;'"),
])
def test_alias_errors(tmp_path, body, message):
    assert message in _error(_cc(tmp_path, "a", body + "\n"))
