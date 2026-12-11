"""yasc `?out T *p`: an out parameter some returns leave unwritten.

Like `out`, the callee never reads *p before writing it; unlike `out`, a
return need not have written it (`if (!ok) return;`).  A caller does not
count the argument as read (an `= undefined` variable needs no value), nor
as written: after the call it may still have none.  An `out` parameter
handed on to a `?out` one may stay unwritten too, inlined or not.
-Wparam-access: a `?out` every return writes says `out`.  A declaration and
a definition say the same of it.  The C header generator and tcc -format
keep it.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
#pragma yasc
bool try_get(?out int *v, int c);
"""
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]
# a body after the prelude: try_get defined here, so -O1 up may inline it
TRY_GET = "bool try_get(?out int *v, int c)\n{\n  if (c)\n  {\n    *v = 4;\n    return true;\n  }\n  return false;\n}\n"


def _compile(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body)
    return subprocess.run(
        [str(TCC), "-Wparam-access", "-Wno-missing-prototypes", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


def _diags(tmp_path, body, *flags):
    proc = _compile(tmp_path, body, *flags)
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error"):
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


CLEAN = {
    "early_return": "void f(?out int *v, int c)\n{\n  if (!c)\n    return;\n  *v = 1;\n}\n",
    "defined_here": TRY_GET,
    "caller_initialised": TRY_GET + "int f(int c)\n{\n  int v = 0;\n  if (try_get(&v, c))\n    return v;\n  return v;\n}\n",
    "caller_uninitialised": TRY_GET + "int f(int c)\n{\n  int v;\n  @discard(try_get(&v, c));\n  v = 5;\n  return v;\n}\n",
    "caller_uninitialised_out_too": TRY_GET
    + "void set(out int *v);\nint f(int c)\n{\n  int v;\n  @discard(try_get(&v, c));\n  set(&v);\n  return v;\n}\n",
    "caller_writes_after": TRY_GET + "int f(int c)\n{\n  int v = undefined;\n  @discard(try_get(&v, c));\n  v = 5;\n  return v;\n}\n",
    "forward_maybe": TRY_GET + "void f(?out int *v, int c)\n{\n  @discard(try_get(v, c));\n}\n",
    "forward_extern": "void f(?out int *v, int c)\n{\n  @discard(try_get(v, c));\n}\n",
    # a variable named out in a conditional is no `?out`
    "conditional_out_name": "int f(int c, int out)\n{\n  return c ?out : 1;\n}\n",
}


@pytest.mark.parametrize("name", sorted(CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CLEAN[name], opt) == []


BAD = {
    "read_before_write": ("void f(?out int *v)\n{\n  if (*v)\n    *v = 2;\n}\n", [(4, "'*v' is read before it is written")]),
    "always_written": (
        "void f(?out int *v)\n{\n  *v = 3;\n}\n",
        [(2, "'v' is ?out, but every return of 'f' writes '*v': say out")],
    ),
    "plain_out_still_enforced": (
        "void f(out int *v, int c)\n{\n  if (!c)\n    return;\n  *v = 1;\n}\n",
        [(4, "'*v' is not written when 'f' returns")],
    ),
    "out_forwarded_to_maybe": (
        TRY_GET + "void f(out int *v, int c)\n{\n  @discard(try_get(v, c));\n}\n",
        [(13, "'*v' may not be written when 'f' returns")],
    ),
    "out_forwarded_to_extern_maybe": (
        "void f(out int *v, int c)\n{\n  @discard(try_get(v, c));\n}\n",
        [(4, "'*v' may not be written when 'f' returns")],
    ),
    "undefined_read_after": (
        TRY_GET + "int f(int c)\n{\n  int v = undefined;\n  @discard(try_get(&v, c));\n  return v;\n}\n",
        [(14, "'v' may be used uninitialized: yasc wants a value on every path")],
    ),
    # a plain local needs no value before a `?out` call either; it may have none after
    "uninitialised_read_after": (
        TRY_GET + "int f(int c)\n{\n  int v;\n  if (try_get(&v, c))\n    return v;\n  return 0;\n}\n",
        [(14, "'v' may be used uninitialized: yasc wants a value on every path")],
    ),
    "uninitialised_address_elsewhere": (
        TRY_GET + "int g(int *p);\nint f(int c)\n{\n  int v;\n  @discard(try_get(&v, c));\n  return g(&v);\n}\n",
        [
            (
                15,
                "the address of 'v' is taken where it may have no value: set it first, pass it to an 'out' "
                "parameter, or declare it '= undefined'",
            )
        ],
    ),
}


@pytest.mark.parametrize("name", sorted(BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_bad(tmp_path, name, opt):
    body, want = BAD[name]
    assert _diags(tmp_path, body, opt) == want


@pytest.mark.parametrize("first,second", [("?out", "out"), ("out", "?out")])
def test_redeclaration_must_agree(tmp_path, first, second):
    body = f"bool g({first} int *v);\nbool g({second} int *v)\n{{\n  *v = 1;\n  return true;\n}}\n"
    proc = _compile(tmp_path, body, "-O1")
    assert proc.returncode != 0
    assert "parameter 1 ('v') differs in ?out / out (whether every return writes it)" in proc.stderr


def test_c_header_drops_it(tmp_path):
    d = tmp_path / "yasc"
    d.mkdir()
    (d / "h.h").write_text("bool try_get(?out int *v, int c);\nint two(in char *s,\n        ?out long *b);\n")
    proc = subprocess.run([str(TCC), "-yasc-c-header", str(d / "h.h")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    c_part = proc.stdout.split("#else", 1)[1]
    assert "?" not in c_part and "out" not in c_part
    assert "bool try_get( int *v, int c) __yl_nonnull(1);" in c_part


def test_format_keeps_it_glued(tmp_path):
    src = tmp_path / "f.c"
    src.write_text("#pragma yasc\nbool  g( ?out int *v ,int c,?out  long *a);\nint h(int c,int out){return c?out:2;}\n")
    proc = subprocess.run([str(TCC), "-format", str(src)], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    assert "bool g(?out int *v, int c, ?out long *a);" in proc.stdout
    assert "return c ? out : 2;" in proc.stdout
