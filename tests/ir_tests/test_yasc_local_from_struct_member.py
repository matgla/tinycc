"""-Wlifetime: a register local is the variable, never frame memory.

The operand of a register local (V0) has the shape of frame memory named in
place, StackLoc[off] as an lval, and carries the frame offset the frontend
gave the local when it was declared: with no slot of its own, that is where
the object declared before it starts.  Read as memory it was:

  - a local struct's member (lt_direct_base): `char *?owned file =
    move(page.file); return file;` moved `page.file` (used after it was
    moved) and `file` leaked at return -- also for `a[0].file`, a second
    struct, a test of the local;
  - the slot alloca keeps its pointer in (lt_alloca_load): `return q;` of a
    malloc'd local declared after `stack(16)` returned "the address of a
    local variable".

lt_frame_mem: StackLoc[off] with no vreg.  The neighbours stay reported: the
local really leaking, the member used after the move, the other member left
owning memory, the alloca buffer itself returned."""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

LEVELS = ["-O0", "-O1", "-O2", "-Os"]

PRELUDE = """\
void *?owned malloc(unsigned long n);
void free(drop void *?owned p);
@discard int use(char *?p);
typedef struct { char *?owned file; } Page1;
typedef struct { char *?owned file; char *?owned name; } Page;
typedef struct { char *?owned file; char *?owned name; int pad[4]; } Page4;
typedef struct { int k; Page p; } Outer;
bool locate(out Page1 *out);
alias void *borrows(frame) stack(unsigned size) = __builtin_alloca;
"""
PRELUDE_LINES = PRELUDE.count("\n")


def _diags(tmp_path, body, opt):
    src = tmp_path / "t.yc"
    src.write_text(PRELUDE + body)
    proc = subprocess.run([str(TCC), "-Wno-missing-prototypes", "-Wno-unused-variable", "-c", "-fmax-errors=0", opt,
                           str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error") and "use of '__builtin_alloca'" not in parts[2]:
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


def _fn(*lines):
    return "".join(line + "\n" for line in lines)


CLEAN = {
    # filled by an out parameter, the member moved into a local, returned
    "out_param": _fn("char *?owned find(void)", "{", "  Page1 page = undefined;", "  @discard(locate(&page));",
                     "  char *?owned file = move(page.file);", "  return file;", "}"),
    # initialised in place, the other member freed
    "in_place": _fn("char *?owned find(void)", "{", "  Page page = {.file = malloc(4), .name = malloc(4)};",
                    "  char *?owned file = move(page.file);", "  page.file = nullptr;", "  free(page.name);",
                    "  return file;", "}"),
    # the second member, a struct larger than two pointers
    "second_member": _fn("char *?owned find(void)", "{", "  Page4 page = {.file = malloc(4), .name = malloc(4)};",
                         "  char *?owned path = move(page.name);", "  page.name = nullptr;", "  free(page.file);",
                         "  return path;", "}"),
    # the local used and freed, not returned
    "freed_local": _fn("void f(void)", "{", "  Page page = {.file = malloc(4), .name = malloc(4)};",
                       "  char *?owned file = move(page.file);", "  free(page.name);", "  use(file);", "  free(file);",
                       "}"),
    # the local assigned again after handing its block on
    "reassigned": _fn("char *?owned find(void)", "{", "  Page page = {.file = malloc(4), .name = nullptr};",
                      "  char *?owned file = move(page.file);", "  free(file);", "  file = malloc(8);",
                      "  return file;", "}"),
    # the local declared before the struct
    "declared_before": _fn("char *?owned find(void)", "{", "  char *?owned file = nullptr;",
                           "  Page page = {.file = malloc(4), .name = nullptr};", "  file = move(page.file);",
                           "  return file;", "}"),
    # from the second of two structs
    "second_struct": _fn("char *?owned find(void)", "{", "  Page a = {.file = nullptr, .name = nullptr};",
                         "  Page b = {.file = malloc(4), .name = nullptr};", "  char *?owned file = move(b.file);",
                         "  return file;", "}"),
    # from an array's first element (its offset is the array's own)
    "array_first": _fn("char *?owned find(void)", "{",
                       "  Page a[2] = {{.file = malloc(4), .name = nullptr}, {.file = nullptr, .name = nullptr}};",
                       "  char *?owned file = move(a[0].file);", "  return file;", "}"),
    "array_second": _fn("char *?owned find(void)", "{",
                        "  Page a[2] = {{.file = nullptr, .name = nullptr}, {.file = malloc(4), .name = nullptr}};",
                        "  char *?owned file = move(a[1].file);", "  return file;", "}"),
    # from a struct inside a struct
    "nested": _fn("char *?owned find(void)", "{", "  Outer o = {.k = 1, .p = {.file = nullptr, .name = malloc(4)}};",
                  "  char *?owned file = move(o.p.name);", "  return file;", "}"),
    # the local tested for null before it is handed on
    "tested": _fn("char *?owned find(void)", "{", "  Page page = {.file = malloc(4), .name = nullptr};",
                  "  char *?owned file = move(page.file);", "  if (!file)", "    return nullptr;", "  use(file);",
                  "  return file;", "}"),
    # stores to the local are not stores to the struct
    "local_stores": _fn("void f(void)", "{", "  Page page = {.file = malloc(4), .name = nullptr};",
                        "  char *?owned t = malloc(2);", "  free(t);", "  t = nullptr;", "  free(page.file);", "}"),
    # a malloc'd local declared after an alloca slot is not the slot
    "after_alloca": _fn("char *?owned find(void)", "{", "  char *buf = stack(16);", "  char *?owned q = malloc(4);",
                        "  use(buf);", "  return q;", "}"),
    "after_alloca_use": _fn("char *?owned find(void)", "{", "  char *buf = stack(16);", "  use(buf);",
                            "  char *?owned q = malloc(4);", "  return q;", "}"),
}

BAD = {
    "local_leaks": (_fn("void f(void)", "{", "  Page page = {.file = malloc(4), .name = nullptr};",
                        "  char *?owned file = move(page.file);", "  use(file);", "}"),
                    (6, "'file' leaks: it still owns memory at the end of its scope")),
    "member_used_after_move": (_fn("char *?owned find(void)", "{", "  Page page = {.file = malloc(4), .name = nullptr};",
                                   "  char *?owned file = move(page.file);", "  use(page.file);", "  return file;",
                                   "}"), (5, "'page.file' is used after it was moved")),
    "array_member_used_after_move": (_fn("char *?owned find(void)", "{",
                                         "  Page a[2] = {{.file = malloc(4), .name = nullptr}, "
                                         "{.file = nullptr, .name = nullptr}};",
                                         "  char *?owned file = move(a[0].file);", "  use(a[0].file);",
                                         "  return file;", "}"), (5, "'a[0].file' is used after it was moved")),
    "other_member_leaks": (_fn("char *?owned find(void)", "{", "  Page page = {.file = malloc(4), .name = malloc(4)};",
                               "  char *?owned file = move(page.file);", "  return file;", "}"), "'page.name'"),
    "nested_member_leaks": (_fn("void f(void)", "{", "  Outer o = {.k = 1, .p = {.file = nullptr, .name = malloc(4)}};",
                                "  char *?owned t = malloc(2);", "  free(t);", "}"),
                            (6, "'o.p.name' leaks: it still owns memory at the end of its scope")),
    "alloca_returned": (_fn("char *view f(char *x)", "{", "  char *?owned q = malloc(4);", "  free(q);",
                            "  char *buf = stack(16);", "  use(x);", "  return buf;", "}"),
                        "the address of a local variable (held in 'buf')"),
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(CLEAN))
def test_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CLEAN[name], opt) == []


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(BAD))
def test_reported(tmp_path, name, opt):
    body, want = BAD[name]
    got = _diags(tmp_path, body, opt)
    if isinstance(want, str):
        assert any(want in msg for _, msg in got), got
    else:
        assert want in got, got
