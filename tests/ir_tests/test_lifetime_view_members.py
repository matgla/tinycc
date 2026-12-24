"""-Wlifetime: a view member of a local struct borrows from the owner whose
pointer is stored in it, as a pointer variable does."""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

LEVELS = ["-O0", "-O1", "-O2", "-Os"]

PRELUDE = """\
void *?owned malloc(unsigned n);
void free(drop void *?owned p);
@discard int use(char *p);
struct V { char *buf; char *name; int len; };
void reinit(struct V *v);
__attribute__((unused)) static char lit[] = "x";
"""
PRELUDE_LINES = PRELUDE.count("\n")


def _diags(tmp_path, body, opt):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body)
    proc = subprocess.run([str(TCC), "-Wno-missing-prototypes", "-c", "-fmax-errors=0", opt, str(src), "-o", str(tmp_path / "t.o")],
                          capture_output=True, text=True)
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error"):
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


def _fn(body):
    return ("void f(void)\n{\n  char *?owned p = malloc(10);\n  if (!p)\n    return;\n" + body + "}\n")


BAD = {
    "initializer": (_fn("  struct V v = {.buf = p};\n  free(p);\n  use(v.buf);\n"), 8),
    "assignment": (_fn("  struct V v = {0};\n  v.name = p;\n  free(p);\n  use(v.name);\n"), 9),
    "offset": (_fn("  struct V v = {0};\n  v.buf = p + 1;\n  free(p);\n  use(v.buf);\n"), 9),
}

CLEAN = {
    "other_member": _fn("  struct V v = {.buf = p, .name = lit};\n  free(p);\n  use(v.name);\n  use(\"\");\n"),
    "used_before_free": _fn("  struct V v = {.buf = p};\n  use(v.buf);\n  free(p);\n"),
    "replaced": _fn("  struct V v = {.buf = p};\n  free(p);\n  v.buf = lit;\n  use(v.buf);\n"),
    "address_passed": _fn("  struct V v = {.buf = p};\n  free(p);\n  reinit(&v);\n  use(v.buf);\n"),
    "address_kept": _fn("  struct V v = {.buf = p};\n  struct V *q = &v;\n  free(p);\n  q->buf = lit;\n  use(v.buf);\n"),
    "member_address": _fn("  struct V v = {.buf = p};\n  char **q = &v.buf;\n  free(p);\n  *q = lit;\n  use(v.buf);\n"),
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(BAD))
def test_reported(tmp_path, name, opt):
    body, line = BAD[name]
    member = "v.name" if name == "assignment" else "v.buf"
    # the prelude's lines are subtracted; the function adds its own five
    want = (line, f"'{member}' is used after 'p', which it borrows from, was freed")
    assert want in _diags(tmp_path, body, opt)


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(CLEAN))
def test_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CLEAN[name], opt) == []
