"""yasc `unsafe_suppress(leak, x);`: one check off for named owned variables.

The selector `leak` keeps "'x' leaks" from being reported for the variables
named -- a stub deallocator (`drop T *?owned p`) whose allocator allocates
nothing yet.  `unsafe { }` cannot do it: the leak is reported at the
function's closing brace, outside any region.  Every other check on the
variables stays (freed twice, the other variables' leaks).  Like
`unused(...)` it says the variables are left alone on purpose, and
-funsafe-report lists it.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

LEVELS = ["-O0", "-O1", "-O2", "-Os"]

PRELUDE = """\
struct a { int x; };
struct a *?owned mk(void);
void free(drop void *?owned p);
"""
PRELUDE_LINES = PRELUDE.count("\n")


def _compile(tmp_path, body, *flags, prelude=PRELUDE):
    src = tmp_path / "t.c"
    src.write_text(prelude + body)
    return subprocess.run(
        [str(TCC), "-Wall", "-Wno-missing-prototypes", "-Wno-cross-tu", "-c", "-fmax-errors=0", *flags,
         str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


def _diags(proc):
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error", "note"):
            where = parts[0].rsplit(":", 1)
            n = int(where[1]) - PRELUDE_LINES if len(where) == 2 and where[1].isdigit() else 0
            out.append((n, parts[1], parts[2]))
    return out


STUB = "void fr(drop struct a *?owned res)\n{\n  unsafe_suppress(leak, res);\n}\n"


@pytest.mark.parametrize("opt", LEVELS)
def test_stub_deallocator_is_clean(tmp_path, opt):
    # no leak, and no unused-parameter warning either
    proc = _compile(tmp_path, STUB, opt)
    assert proc.returncode == 0, proc.stderr
    assert not [d for d in _diags(proc) if d[1] != "note"], proc.stderr


def test_without_it_the_stub_leaks(tmp_path):
    proc = _compile(tmp_path, "void fr(drop struct a *?owned res)\n{\n  unused(res);\n}\n")
    assert proc.returncode != 0
    assert (4, "error", "'res' leaks: it still owns memory at the end of the function") in _diags(proc), proc.stderr


@pytest.mark.parametrize("opt", LEVELS)
def test_only_the_named_variable(tmp_path, opt):
    body = ("void fr(drop struct a *?owned res, drop struct a *?owned r2)\n{\n"
            "  unsafe_suppress(leak, res);\n  unused(r2);\n}\n")
    proc = _compile(tmp_path, body, opt)
    d = _diags(proc)
    assert (5, "error", "'r2' leaks: it still owns memory at the end of the function") in d, proc.stderr
    assert not any("'res' leaks" in m for _, _, m in d), proc.stderr


def test_several_names(tmp_path):
    body = ("void fr(drop struct a *?owned res, drop struct a *?owned r2)\n{\n"
            "  unsafe_suppress(leak, res, r2);\n}\n")
    proc = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("opt", LEVELS)
def test_other_checks_stay(tmp_path, opt):
    body = ("void fr(drop struct a *?owned res)\n{\n"
            "  unsafe_suppress(leak, res);\n  free(res);\n  free(res);\n}\n")
    proc = _compile(tmp_path, body, opt)
    assert proc.returncode != 0
    assert (5, "error", "'res' is freed twice") in _diags(proc), proc.stderr


def test_local_assigned_again(tmp_path):
    body = ("int g(void)\n{\n  struct a *?owned p = mk();\n"
            "  unsafe_suppress(leak, p);\n  p = mk();\n  return p ? p->x : 0;\n}\n")
    proc = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert not any("leaks" in m for _, _, m in _diags(proc)), proc.stderr


def test_unknown_selector(tmp_path):
    proc = _compile(tmp_path, "void fr(drop struct a *?owned res)\n{\n  unsafe_suppress(lek, res);\n}\n")
    assert proc.returncode != 0
    assert (3, "error", "unsafe_suppress(...) takes what it turns off first: 'leak', not 'lek'") in _diags(proc), \
        proc.stderr


def test_view_owns_nothing(tmp_path):
    proc = _compile(tmp_path, "void fr(struct a *p)\n{\n  unsafe_suppress(leak, p);\n}\n")
    assert proc.returncode != 0
    assert (3, "error", "unsafe_suppress(leak, ...): 'p' owns nothing, so it cannot leak") in _diags(proc), \
        proc.stderr


def test_not_a_variable(tmp_path):
    proc = _compile(tmp_path, "void fr(drop struct a *?owned res)\n{\n  unsafe_suppress(leak, mk);\n  free(res);\n}\n")
    assert proc.returncode != 0
    assert any("names the function's parameters or locals: 'mk' is not one" in m for _, _, m in _diags(proc)), \
        proc.stderr


def test_unsafe_report_lists_it(tmp_path):
    proc = _compile(tmp_path, STUB, "-funsafe-report")
    assert proc.returncode == 0, proc.stderr
    assert (3, "note", "unsafe_suppress(leak, ...)") in _diags(proc), proc.stderr


def test_a_name_in_scope_wins(tmp_path):
    body = ("int unsafe_suppress(int a, int b);\nint leak;\n"
            "int fr(int x)\n{\n  return unsafe_suppress(leak, x);\n}\n")
    proc = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr


def test_regular_c_has_no_word(tmp_path):
    proc = _compile(tmp_path, "int unsafe_suppress(int a);\nint fr(int x)\n{\n  unsafe_suppress(x);\n  return x;\n}\n",
                    "-ccompat", prelude="")
    assert proc.returncode == 0, proc.stderr
