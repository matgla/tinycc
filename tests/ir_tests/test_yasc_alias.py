"""yasc `alias T NAME(PARAMS) = TARGET;`: another name of a function or a builtin.

- TARGET a function: NAME is declared with the type the alias writes (which
  must agree with TARGET's), and its symbol is TARGET's -- a call of NAME is a
  call of TARGET, checked against the alias's own type (its ownership words).
- TARGET a compiler builtin (__builtin_alloca): every use of NAME reads as it.
- An exported alias follows the module's namespace like any export (M.NAME,
  `as c` c.NAME, `import M *` NAME); the module's C header gets
  `#define NAME(PARAMS) TARGET(PARAMS)`.  docs/yasc/modules.md, "Aliases".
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
        [str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}", *flags, str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _header(tmp_path, body, name="m"):
    proc = _cc(tmp_path, name, body, f"-fmodule-header={tmp_path / 'inc'}")
    return proc, tmp_path / "inc" / (name + ".h")


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


def _undefined(obj):
    out = subprocess.run([OBJDUMP, "-t", str(obj)], capture_output=True, text=True, check=True).stdout
    return {line.split()[-1] for line in out.splitlines() if "*UND*" in line}


MODULE = """module m;
#include <stddef.h>

export public {
  void *?owned(m_free) m_alloc(size_t n);
  void m_free(drop void *?owned p);
  int m_printf(char *fmt, ...);
  alias void *borrows(frame) m_stack(size_t size) = __builtin_alloca;
  alias void *?owned(m_free) m_new(size_t count) = m_alloc;
  alias int m_print(char *fmt, ...) = m_printf;
}

void *?owned(m_free) m_alloc(size_t n) { unused(n); return nullptr; }
void m_free(drop void *?owned p) { unsafe_suppress(leak, p); }
int m_printf(char *fmt, ...) { unused(fmt); return 0; }
"""


def test_header_gets_a_macro_per_alias(tmp_path):
    proc, hdr = _header(tmp_path, MODULE)
    assert proc.returncode == 0, proc.stderr
    text = hdr.read_text()
    assert "#define m_stack(size) __builtin_alloca(size)\n" in text
    assert "#define m_new(count) m_alloc(count)\n" in text
    # variadic: (...) and __VA_ARGS__, so a call with no variable arguments holds
    assert "#define m_print(...) m_printf(__VA_ARGS__)\n" in text
    assert "alias" not in text
    # in the C declarations' arm, after what it names
    assert text.index("#else") < text.index("m_alloc(size_t") < text.index("#define m_new")


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_header_serves_another_compiler(tmp_path):
    proc, hdr = _header(tmp_path, MODULE)
    assert proc.returncode == 0, proc.stderr
    use = tmp_path / "use.c"
    use.write_text(f'#include "{hdr}"\n'
                   "int f(void) { void *p = m_new(4); m_free(p); char *s = m_stack(8); s[0] = 0;\n"
                   "  return m_print(\"x\") + m_print(\"%d\", 1) + s[0]; }\n")
    out = subprocess.run([GCC, "-c", str(use), "-o", str(tmp_path / "use.o")], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
def test_importer_calls_the_target(tmp_path):
    assert _cc(tmp_path, "m", MODULE).returncode == 0
    use = """import m;
import m as q;
int f(size_t n) {
  char *p = m.m_stack(n);
  char *r = q.m_stack(4);
  void *?owned(m.m_free) o = m.m_new(3);
  m.m_free(move(o));
  @discard(m.m_print("x %d", 1));
  return p[0] + r[0];
}
"""
    proc = _cc(tmp_path, "u", use)
    assert proc.returncode == 0, proc.stderr
    # the aliases have no symbols: m_alloc and m_printf are called, alloca inlined
    assert _undefined(tmp_path / "u.o") == {"m_alloc", "m_free", "m_printf"}


def test_alias_follows_the_namespace(tmp_path):
    assert _cc(tmp_path, "m", MODULE).returncode == 0
    proc = _cc(tmp_path, "u", "import m;\nvoid f(void) { void *?owned(m.m_free) o = m_new(3); m.m_free(move(o)); }\n")
    assert "write m.m_new" in _error(proc)
    proc = _cc(tmp_path, "u", "import m *;\nvoid f(void) { void *?owned(m_free) o = m_new(3); m_free(move(o)); }\n")
    assert proc.returncode == 0, proc.stderr


def test_alias_type_is_checked_at_the_call(tmp_path):
    # the alias's own result type (owned) holds the caller: a leak is an error
    assert _cc(tmp_path, "m", MODULE).returncode == 0
    proc = _cc(tmp_path, "u", "import m;\nvoid f(void) { void *?owned(m.m_free) o = m.m_new(3); }\n")
    assert "leaks" in _error(proc)


def test_a_local_hides_the_alias(tmp_path):
    assert _cc(tmp_path, "m", MODULE).returncode == 0
    proc = _cc(tmp_path, "u", "import m *;\nint f(void) { int m_stack = 3; return m_stack; }\n")
    assert proc.returncode == 0, proc.stderr


def test_alias_of_a_private_function(tmp_path):
    body = """#pragma yasc
static int twice(int x) { return 2 * x; }
alias int dbl(int x) = twice;
int g(void);
int g(void) { return dbl(4); }
"""
    proc = _cc(tmp_path, "p", body)
    assert proc.returncode == 0, proc.stderr


def test_alias_is_a_name_elsewhere(tmp_path):
    body = "#pragma yasc\nint alias;\nvoid f(void);\nvoid f(void) { alias = 1; int *p = &alias; *p = 2; }\n"
    proc = _cc(tmp_path, "p", body)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("body, message", [
    ("int twice(int x);\nalias long dbl(int x) = twice;\n", "does not match its target"),
    ("int twice(int x);\nalias int dbl(int) = twice;\n", "names its parameters"),
    ("int k;\nalias int dbl(int x) = k;\n", "'k' is not a function"),
    ("alias int dbl(int x) = nothere;\n", "'nothere' is not declared"),
    ("int k;\nalias int j = k;\n", "wants a function declarator"),
    ("int twice(int x);\nalias int dbl(int x);\n", "needs its target"),
    ("int twice(int x);\nalias int dbl(int x) = twice, int e(int x) = twice;\n", "one alias per declaration"),
    ("int dbl(int x);\nalias int dbl(int x) = dbl;\n", "names itself"),
])
def test_errors(tmp_path, body, message):
    assert message in _error(_cc(tmp_path, "p", "#pragma yasc\n" + body))


def test_exported_alias_of_a_private_function(tmp_path):
    body = """module m;
static int twice(int x);
export public { alias int dbl(int x) = twice; }
static int twice(int x) { return 2 * x; }
"""
    assert "names the module's private 'twice'" in _error(_cc(tmp_path, "m", body))


@pytest.mark.parametrize("second", [
    "alias int f(int a, int b) = sub(b, a);",
    "alias int f(int a, int b) = add(a, b);",
])
def test_an_alias_said_again_with_another_meaning_is_refused(tmp_path, second):
    proc = _cc(tmp_path, "m", "#pragma yasc\nint sub(int a, int b);\nint add(int a, int b);\n"
                              "alias int f(int a, int b) = sub(a, b);\n" + second + "\n")
    assert "already names" in _error(proc)


def test_an_alias_cannot_take_a_defined_functions_name(tmp_path):
    proc = _cc(tmp_path, "m", "#pragma yasc\nint f(int a) { return a + 1; }\nint g(int a) { return a + 2; }\n"
                              "alias int f(int a) = g;\n")
    assert "is already defined" in _error(proc)


def test_the_same_alias_may_be_said_again(tmp_path):
    proc = _cc(tmp_path, "m", "#pragma yasc\nint g(int a);\nint sub(int a, int b);\n"
                              "alias int f(int a) = g;\nalias int f(int a) = g;\n"
                              "alias int r(int a, int b) = sub(b, a);\nalias int r(int a, int b) = sub(b, a);\n"
                              "int h(void) { return f(1) + r(2, 3); }\n")
    assert proc.returncode == 0, proc.stderr


def test_an_alias_keeps_the_targets_nullability(tmp_path):
    proc = _cc(tmp_path, "m", "module m;\nexport public {\n  struct S { int v; };\n  typedef struct S S;\n"
                              "  void release(drop S *?owned p);\n  S *?owned(release) find(int k);\n"
                              "  alias S *owned(release) f2(int k) = find;\n}\n"
                              "void release(drop S *?owned p) { unsafe_suppress(leak, p); }\n"
                              "S *?owned(release) find(int k) { unused(k); return nullptr; }\n")
    assert "? (may be null)" in _error(proc)


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_header_macros_are_c(tmp_path):
    body = """module m;
export public {
  long long wide(int x) __asm__("wide_impl");
  alias long long wide2(int x) = wide;
  int sub(int x);
  alias int f(int sub) = sub;
  alias bool addo(int a, int b, inout int *r) = __builtin_add_overflow;
}
long long wide(int x) { return x; }
int sub(int x) { return x + 1; }
"""
    proc, hdr = _header(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    use = tmp_path / "use.c"
    use.write_text(f'#include "{hdr}"\n'
                   "long long g(int *r) { return wide2(1) + f(5) + addo(1, 2, r); }\n")
    gcc = subprocess.run([GCC, "-std=gnu11", "-Werror=implicit-function-declaration", "-c", str(use),
                          "-o", str(tmp_path / "use.o")], capture_output=True, text=True)
    assert gcc.returncode == 0, gcc.stderr
