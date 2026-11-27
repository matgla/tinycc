"""yasc: a `borrows(p)` result one pointer level below `p` points at what p points at.

`char *?borrows(cursor) next_field(inout char **cursor)` hands out a pointer
into `*cursor`, not into the `char *` the argument points to.  Called with
`&cur`, the result is what `cur` holds, not the address of the local `cur`
(lifetime.c dp_block, the call's bderef): a static or a heap buffer is fine
in a global, a local buffer is not.  `cur` is followed with its address
taken; a call that may write through `&cur` leaves what it may hold as it
was, as a global's.  A result at the parameter's own level (`char **`), or
a `void *` one (it may be the argument itself), still borrows the argument.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

LEVELS = ["-O0", "-O1", "-O2", "-Os"]

PRELUDE = """\
#pragma yasc
void free(drop void *?owned p);
void *?owned malloc(unsigned long n);
struct ent { const char *?name; const char *?dir; };
char line[64];
char *?owned heap;
struct ent e;
const char *?g;
char *?*?gp;
void *?gv;
inout char *?borrows(cursor) next(inout char **cursor);
inout char **borrows(cursor) self(inout char **cursor);
inout char *borrows(p) id(inout char *p);
inout void *borrows(cursor) raw(inout char **cursor);
void use(inout char **p);
"""
PRELUDE_LINES = PRELUDE.count("\n")
LOCAL = "the address of a local variable is stored in global '{}', which outlives 'f'"


def _run(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body)
    return subprocess.run(
        [str(TCC), "-Wno-missing-prototypes", "-c", *flags, str(src), "-o",
         str(tmp_path / "t.o")],
        capture_output=True, text=True, cwd=tmp_path,
    )


def _diags(proc):
    """(line in the body, message) of every error and warning"""
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(":", 3)
        if len(parts) == 4 and parts[1].isdigit() and parts[2].strip() in ("error", "warning"):
            out.append((int(parts[1]) - PRELUDE_LINES, parts[3].strip()))
    return out


CLEAN = {
    # getmntent: fields of a static line stored in a static struct
    "member_static_buffer": "void f(void)\n{\n  char *cur = line;\n  char *?a = next(&cur);\n"
                            "  if (a)\n    e.name = a;\n}\n",
    "member_owned_global": "void f(void)\n{\n  if (!heap)\n    return;\n  char *cur = heap;\n"
                           "  char *?a = next(&cur);\n  char *?b = next(&cur);\n  if (a && b)\n  {\n"
                           "    e.name = a;\n    e.dir = b;\n  }\n}\n",
    "plain_global": "void f(void)\n{\n  char *cur = line;\n  g = next(&cur);\n}\n",
    "cursor_reset": "void f(void)\n{\n  char buf[4] = {0};\n  char *cur = buf;\n  cur = line;\n"
                    "  e.name = next(&cur);\n}\n",
    "after_a_call_reset": "void f(void)\n{\n  char buf[4] = {0};\n  char *cur = buf;\n  use(&cur);\n"
                          "  cur = line;\n  g = next(&cur);\n}\n",
    "in_a_loop": "void f(int n)\n{\n  char *cur = line;\n  while (n--)\n  {\n    char *?a = next(&cur);\n"
                 "    if (!a)\n      return;\n    e.name = a;\n  }\n}\n",
}

BAD = {
    # at the parameter's level: the result is the argument
    "same_level": ("void f(void)\n{\n  char buf[4] = {0};\n  e.name = id(buf);\n}\n", 4, "e"),
    "returns_the_pointer": ("void f(void)\n{\n  char *cur = line;\n  gp = self(&cur);\n}\n", 4, "gp"),
    "void_result": ("void f(void)\n{\n  char *cur = line;\n  gv = raw(&cur);\n}\n", 4, "gv"),
    # what the cursor holds: a local buffer
    "local_buffer_through_cursor": ("void f(void)\n{\n  char buf[4] = {0};\n  char *cur = buf;\n"
                                    "  e.name = next(&cur);\n}\n", 5, "e"),
    "second_field": ("void f(void)\n{\n  char buf[4] = {0};\n  char *cur = buf;\n  char *?a = next(&cur);\n"
                     "  char *?b = next(&cur);\n  e.name = a;\n  e.dir = b;\n}\n", 8, "e"),
    "on_one_path": ("void f(int c)\n{\n  char buf[4] = {0};\n  char *cur = line;\n  if (c)\n    cur = buf;\n"
                    "  g = next(&cur);\n}\n", 7, "g"),
    "after_a_call": ("void f(void)\n{\n  char buf[4] = {0};\n  char *cur = buf;\n  use(&cur);\n  g = cur;\n}\n",
                     6, "g"),
    # still a local's address through a followed variable
    "local_buffer_same_level": ("void f(void)\n{\n  char buf[4] = {0};\n  char *p = buf;\n  g = id(p);\n}\n",
                                5, "g"),
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(CLEAN))
def test_clean(tmp_path, name, opt):
    proc = _run(tmp_path, CLEAN[name], opt)
    assert proc.returncode == 0 and _diags(proc) == [], proc.stderr


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(BAD))
def test_reported(tmp_path, name, opt):
    body, line, glob = BAD[name]
    proc = _run(tmp_path, body, opt)
    assert proc.returncode != 0 and (line, LOCAL.format(glob)) in _diags(proc), proc.stderr
