"""yasc `takes(p)` on a result (docs/static_analysis_todo.md): the result
takes over what the owned parameter p owned -- not necessarily the same
pointer (realloc may move the block).

With a `maybe` result, success is the result's own test: valid -> p was
consumed; null -> p is untouched and still the caller's.  Without `maybe`, p
always moves.  Caller: `q = realloc(p, n); if (!q) { free(p); ... }` is
clean; using p where q is valid is reported, `p = realloc(p, n)` may leak p.
Callee: a path returning null must leave p to the caller ("'f' returns null
but 'p' was freed"); a valid path must have consumed it (the usual leak).
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
#pragma yasc
void free(drop void *?owned p);
void *?owned malloc(unsigned n);
void *?@(owned, takes(p)) grow(void *owned p, unsigned n);
void *@(owned, takes(p)) wrap(void *owned p);
@discard int use(void *p);
"""
PRELUDE_LINES = PRELUDE.count("\n")
START = "void f(unsigned n)\n{\n  void *?owned p = malloc(4);\n  if (!p)\n    return;\n"


def _compile(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body)
    return subprocess.run(
        [str(TCC), "-ccompat", "-Wlifetime", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


def _diags(tmp_path, body, *flags):
    proc = _compile(tmp_path, body, *flags)
    assert proc.returncode == 0, proc.stderr
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] == "warning":
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


LEVELS = ["-O0", "-O1", "-O2", "-Os"]

CALLER_CLEAN = {
    "freed_on_failure": START + "  void *?owned q = grow(move(p), n);\n  if (!q)\n  {\n    free(p);\n    return;\n  }\n"
    "  free(q);\n}\n",
    "tested_the_other_way": START + "  void *?owned q = grow(move(p), n);\n  if (q)\n    free(q);\n  else\n    free(p);\n}\n",
    "no_maybe_always_moves": START + "  void *owned q = wrap(move(p));\n  free(q);\n}\n",
    # p given a value of its own where q is valid: a later test of q no
    # longer says anything about p (a test's `defer free(p)` frees null)
    "nulled_where_valid_then_tested_again": START + "  void *?owned q = grow(move(p), n);\n  if (q)\n    p = nullptr;\n"
    "  if (!q)\n  {\n    free(p);\n    return;\n  }\n  free(q);\n  free(p);\n}\n",
    "nulled_in_else_of_empty_null_branch": START + "  void *?owned q = grow(move(p), n);\n  if (!q)\n  {\n  }\n"
    "  else\n  {\n    free(q);\n    p = nullptr;\n  }\n  if (p)\n    use(p);\n  free(p);\n}\n",
    "nulled_then_tested_again_with_q_kept": START + "  void *?owned q = grow(move(p), n);\n  if (q)\n    p = nullptr;\n"
    "  if (q)\n    use(q);\n  free(q);\n  free(p);\n}\n",
}


@pytest.mark.parametrize("name", sorted(CALLER_CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_caller_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CALLER_CLEAN[name], opt) == []


CALLER_BAD = {
    "used_where_valid": (
        START + "  void *?owned q = grow(move(p), n);\n  if (q)\n    use(p);\n  free(q);\n  free(p);\n}\n",
        8,
        "'p' is used after it was moved",
    ),
    "assigned_back": (
        START + "  p = grow(move(p), n);\n  free(p);\n}\n",
        6,
        "'p' leaks: it may still own memory when it is assigned again",
    ),
    "failure_path_leaks": (
        START + "  void *?owned q = grow(move(p), n);\n  if (!q)\n    return;\n  free(q);\n}\n",
        8,
        "'p' leaks: it still owns memory at return",
    ),
}


@pytest.mark.parametrize("name", sorted(CALLER_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_caller_reported(tmp_path, name, opt):
    body, line, msg = CALLER_BAD[name]
    assert (line, msg) in _diags(tmp_path, body, opt)


# p moved out of a member first: it owns what the member owned, as a local
# or a global would (a member not followed yet must not leave it owning nothing)
MEMBER = "void *?@(owned, takes(v)) regrow(void *?owned v, unsigned n);\nstruct s\n{\n  void *?owned line;\n};\n"
MEMBER_CLEAN = {
    "through_pointer_freed_on_failure": MEMBER + "int f(inout struct s *gf, unsigned n)\n{\n"
    "  void *?owned p = move(gf->line);\n  gf->line = nullptr;\n  void *?owned q = regrow(move(p), n);\n"
    "  if (!q)\n  {\n    free(p);\n    return 0;\n  }\n  free(q);\n  return 1;\n}\n",
    "through_pointer_put_back_on_failure": MEMBER + "int f(inout struct s *gf, unsigned n)\n{\n"
    "  void *?owned p = move(gf->line);\n  gf->line = nullptr;\n  void *?owned q = regrow(move(p), n);\n"
    "  if (!q)\n  {\n    gf->line = move(p);\n    return 0;\n  }\n  gf->line = move(q);\n  return 1;\n}\n",
    "global_struct": MEMBER + "static struct s gs;\nint f(unsigned n)\n{\n"
    "  void *?owned p = move(gs.line);\n  gs.line = nullptr;\n  void *?owned q = regrow(move(p), n);\n"
    "  if (!q)\n  {\n    free(p);\n    return 0;\n  }\n  free(q);\n  return 1;\n}\n",
    "moved_on_unchanged": MEMBER + "void f(inout struct s *gf)\n{\n"
    "  void *?owned p = move(gf->line);\n  gf->line = nullptr;\n  free(p);\n}\n",
}


@pytest.mark.parametrize("name", sorted(MEMBER_CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_member_origin_clean(tmp_path, name, opt):
    assert _diags(tmp_path, MEMBER_CLEAN[name], opt) == []


MEMBER_BAD = {
    "moved_out_and_dropped": (
        MEMBER + "void f(inout struct s *gf)\n{\n  void *?owned p = move(gf->line);\n  gf->line = nullptr;\n}\n",
        10,
        "'p' leaks: it still owns memory at the end of its scope",
    ),
    "failure_path_leaks": (
        MEMBER + "int f(inout struct s *gf, unsigned n)\n{\n  void *?owned p = move(gf->line);\n"
        "  gf->line = nullptr;\n  void *?owned q = regrow(move(p), n);\n  if (!q)\n    return 0;\n"
        "  free(q);\n  return 1;\n}\n",
        12,
        "'p' leaks: it still owns memory at return",
    ),
}


@pytest.mark.parametrize("name", sorted(MEMBER_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_member_origin_reported(tmp_path, name, opt):
    body, line, msg = MEMBER_BAD[name]
    assert (line, msg) in _diags(tmp_path, body, opt)


# p null, or maybe null (null on a loop's first trip): it owns nothing, but a
# null result still leaves it to the caller as it was -- the null result's
# path may use it again (realloc(nullptr, n) failing hands nullptr back)
MAYBE_NULL = "void *?@(owned, takes(v)) regrow(void *?owned v, unsigned n);\nint more(void);\n"
GROW_LOOP = (
    MAYBE_NULL + "void *?owned f(void)\n{\n  void *?owned items = nullptr;\n  unsigned count = 0;\n"
    "  while (more())\n  {\n    void *?owned old = move(items);\n    items = nullptr;\n"
    "    void *?owned g = regrow(move(old), count + 1);\n    if (g == nullptr)\n    {\n"
    "      items = move(old);\n      return items;\n    }\n    %s\n    count++;\n  }\n  return items;\n}\n"
)
MAYBE_NULL_CLEAN = {
    "loop_put_back_on_failure": GROW_LOOP % "items = move(g);",
    "null_returned_on_failure": MAYBE_NULL + "void *?owned f(unsigned n)\n{\n  void *?owned p = nullptr;\n"
    "  void *?owned q = regrow(move(p), n);\n  if (q == nullptr)\n    return move(p);\n  return q;\n}\n",
    "maybe_null_freed_on_failure": MAYBE_NULL + "void f(unsigned n)\n{\n  void *?owned p = nullptr;\n"
    "  if (more())\n    p = malloc(4);\n  void *?owned q = regrow(move(p), n);\n  if (!q)\n  {\n    free(p);\n"
    "    return;\n  }\n  free(q);\n}\n",
}


@pytest.mark.parametrize("name", sorted(MAYBE_NULL_CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_maybe_null_clean(tmp_path, name, opt):
    assert _diags(tmp_path, MAYBE_NULL_CLEAN[name], opt) == []


MAYBE_NULL_BAD = {
    # valid result: p moved, null or not
    "loop_used_where_valid": (GROW_LOOP % "items = move(g);\n    use(old);", 18, "'old' is used after it was moved"),
    "null_used_where_valid": (
        MAYBE_NULL + "void f(unsigned n)\n{\n  void *?owned p = nullptr;\n  void *?owned q = regrow(move(p), n);\n"
        "  if (q)\n    use(p);\n  free(q);\n}\n",
        8,
        "'p' is used after it was moved",
    ),
    "maybe_null_failure_path_leaks": (
        MAYBE_NULL + "void f(unsigned n)\n{\n  void *?owned p = nullptr;\n  if (more())\n    p = malloc(4);\n"
        "  void *?owned q = regrow(move(p), n);\n  if (!q)\n    return;\n  free(q);\n}\n",
        10,
        "'p' leaks: it may still own memory at return",
    ),
}


@pytest.mark.parametrize("name", sorted(MAYBE_NULL_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_maybe_null_reported(tmp_path, name, opt):
    body, line, msg = MAYBE_NULL_BAD[name]
    assert (line, msg) in _diags(tmp_path, body, opt)


CALLEE = "void *?@(owned, takes(p)) g(void *owned p, unsigned n)\n{\n  void *?owned q = malloc(n);\n"


def test_callee_clean(tmp_path):
    body = CALLEE + "  if (!q)\n    return 0;\n  free(p);\n  return q;\n}\n"
    assert _diags(tmp_path, body) == []


def test_callee_frees_on_failure(tmp_path):
    body = CALLEE + "  if (!q)\n  {\n    free(p);\n    return 0;\n  }\n  free(p);\n  return q;\n}\n"
    assert (7, "'g' returns null but 'p' was freed: takes(p) leaves it to the caller") in _diags(tmp_path, body)


def test_callee_keeps_it_on_success(tmp_path):
    body = CALLEE + "  if (!q)\n    return 0;\n  return q;\n}\n"
    assert (6, "'p' leaks: it still owns memory at return") in _diags(tmp_path, body)



FORWARD = "void *?@(owned, takes(p)) g(void *owned p, unsigned n)\n{\n"
CALLEE_FORWARD = {
    # reallocarray: the result of a takes(p) call returned as it is
    "direct": FORWARD + "  if (n > 100)\n    return 0;\n  return grow(move(p), n);\n}\n",
    "through_local": FORWARD + "  void *?owned q = grow(move(p), n);\n  return q;\n}\n",
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(CALLEE_FORWARD))
def test_callee_forwards_takes_result(tmp_path, name, opt):
    assert _diags(tmp_path, CALLEE_FORWARD[name], opt) == []


@pytest.mark.parametrize("opt", LEVELS)
def test_callee_forwards_other_variable(tmp_path, opt):
    # what the call took is a local, not p: p leaks, and on null so does l
    body = FORWARD + "  void *?owned l = malloc(n);\n  if (!l)\n    return 0;\n  free(p);\n  return grow(move(l), n);\n}\n"
    assert any(msg.startswith("'l' ") and "leaks" in msg for _, msg in _diags(tmp_path, body, opt))



# a return that may be null: on null the caller still owns p, so p must not
# have been freed on that path (a double free at the caller otherwise)
CALLEE_MAYBE_NULL_BAD = {
    "freed_then_maybe": (CALLEE + "  free(p);\n  return q;\n}\n", 5,
                         "'g' may return null but 'p' was freed: takes(p) leaves it to the caller"),
    "maybe_freed_then_maybe": (CALLEE + "  if (n > 1)\n    free(p);\n  else\n    free(p);\n  return q;\n}\n", 8,
                               "'g' may return null but 'p' was freed: takes(p) leaves it to the caller"),
    "freed_on_some_paths": (CALLEE + "  if (n > 1)\n    free(p);\n  return q;\n}\n", 6,
                            "'g' may return null but 'p' may have been freed: takes(p) leaves it to the caller"),
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(CALLEE_MAYBE_NULL_BAD))
def test_callee_maybe_null_after_free(tmp_path, name, opt):
    body, line, msg = CALLEE_MAYBE_NULL_BAD[name]
    assert (line, msg) in _diags(tmp_path, body, opt)


@pytest.mark.parametrize("opt", LEVELS)
def test_callee_frees_only_when_valid(tmp_path, opt):
    # q's own test decides: freed exactly when q is returned valid
    body = CALLEE + "  if (q)\n    free(p);\n  return q;\n}\n"
    assert _diags(tmp_path, body, opt) == []


ERRORS = {
    "not_owned_result": ("void *?@(view, takes(p)) f(void *owned p, char *s);", "takes(p): the result must be owned, or an error union"),
    "unknown": ("void *@(owned, takes(x)) f(void *owned p);", "takes(x): no parameter is called 'x'"),
    "view_parameter": ("void *@(owned, takes(p)) f(void *p);", "takes(p): 'p' must be an owned parameter that is not drop"),
    "drop_parameter": (
        "void *@(owned, takes(p)) f(drop void *owned p);",
        "takes(p): 'p' must be an owned parameter that is not drop",
    ),
    "not_a_function": ("void *@(owned, takes(p)) v;", "takes(p): only a function's result takes a parameter over"),
}


@pytest.mark.parametrize("name", sorted(ERRORS))
def test_errors(tmp_path, name):
    decl, msg = ERRORS[name]
    proc = _compile(tmp_path, decl + "\n")
    assert proc.returncode != 0
    assert [l.split("error: ", 1)[1] for l in proc.stderr.splitlines() if "error: " in l][0] == msg


# `!T` with takes(p) after the result's type (no '*' to carry it): an error
# leaves p to the caller, success took it.  The caller's catch / failing try
# owns p again; the callee's error exits must still have it.
EU_PRELUDE = """\
#pragma yasc
void free(drop void *?owned p);
void *?owned malloc(unsigned n);
@discard int use(void *p);
int takes(int v);
!void takes(item) push(void *owned item);
void *?owned slot;
"""
EU_LINES = EU_PRELUDE.count("\n")
EU_START = "!void f(void)\n{\n  void *?owned it = malloc(4);\n  if (!it)\n    return error.NoMem;\n"


def _eu_diags(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(EU_PRELUDE + body)
    proc = subprocess.run(
        [str(TCC), "-ccompat", "-Wlifetime", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stderr
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] == "warning":
            out.append((int(parts[0].rsplit(":", 1)[1]) - EU_LINES, parts[2]))
    return out


EU_CLEAN = {
    "catch_frees": EU_START + "  push(move(it)) catch |e| { free(it); return e; };\n}\n",
    "catch_keeps": EU_START + "  push(move(it)) catch |e| { slot = move(it); return e; };\n}\n",
    "callee_keeps_or_fails": "!void takes(item) keep(void *owned item)\n{\n  if (slot)\n    return error.Busy;\n"
    "  slot = move(item);\n}\n",
    "callee_try_forwards": "!void takes(item) fwd(void *owned item)\n{\n  try push(move(item));\n}\n",
    "callee_return_forwards": "!void takes(item) fwd(void *owned item)\n{\n  return push(move(item));\n}\n",
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(EU_CLEAN))
def test_errunion_clean(tmp_path, name, opt):
    assert [d for d in _eu_diags(tmp_path, EU_CLEAN[name], opt) if "prototype" not in d[1]] == []


EU_BAD = {
    "try_failure_leaks": (EU_START + "  try push(move(it));\n}\n", 6, "'it' leaks: it still owns memory at return"),
    "callee_frees_on_error": (
        "!void takes(item) keep(void *owned item)\n{\n  if (slot)\n  {\n    free(item);\n    return error.Busy;\n  }\n"
        "  slot = move(item);\n}\n",
        6,
        "'keep' returns an error but 'item' was freed: takes(item) leaves it to the caller",
    ),
    "callee_keeps_on_success": (
        "!void takes(item) keep(void *owned item)\n{\n  if (slot)\n    return error.Busy;\n  return;\n}\n",
        5,
        "'item' leaks: it still owns memory at return",
    ),
}


@pytest.mark.parametrize("opt", LEVELS)
def test_errunion_used_after_success(tmp_path, opt):
    # past the catch the call took it.  (The word after "was" is the variable's
    # last move anywhere -- the catch's free -- not this path's: an old
    # imprecision of the report shared with pointer takes.)
    body = EU_START + "  push(move(it)) catch |e| { free(it); return e; };\n  use(it);\n}\n"
    assert any(line == 7 and msg.startswith("'it' is used after it was") for line, msg in _eu_diags(tmp_path, body, opt))


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(EU_BAD))
def test_errunion_reported(tmp_path, name, opt):
    body, line, msg = EU_BAD[name]
    assert (line, msg) in _eu_diags(tmp_path, body, opt)


EU_ERRORS = {
    "int_result": ("int takes(item) f(void *owned item);", "takes(item): an int status says which value means item was taken"),
    "unknown": ("!void takes(zz) f(void *owned item);", "takes(zz): no parameter is called 'zz'"),
    "not_a_function": ("!void takes(x) v;", "takes(x): only a function's result takes a parameter over"),
}


@pytest.mark.parametrize("name", sorted(EU_ERRORS))
def test_errunion_errors(tmp_path, name):
    decl, msg = EU_ERRORS[name]
    src = tmp_path / "t.c"
    src.write_text("#pragma yasc\n" + decl + "\n")
    proc = subprocess.run([str(TCC), "-ccompat", "-c", str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    assert proc.returncode != 0 and msg in proc.stderr, proc.stderr


def test_takes_still_names_a_function(tmp_path):
    # `int takes(int v)` (in the prelude) and a call of it: a function called takes
    body = "int g(void)\n{\n  return takes(1);\n}\n"
    assert [d for d in _eu_diags(tmp_path, body) if "prototype" not in d[1]] == []


# C ABI: `int takes(p, ok: 0)` / `ok: >= 0` -- the int status says whether p
# was taken (docs/static_analysis_todo.md).  The caller's test of the status
# splits p (ok: taken; a failure: still the caller's); the callee's returns
# must be constants, a status tested on that path, or the status of the call
# that took p, forwarded under the same convention.
ST_PRELUDE = """\
#pragma yasc
void free(drop void *?owned p);
void *?owned malloc(unsigned n);
@discard int use(void *p);
int helper(void);
int takes(item, ok: 0) q_push(void *owned item);
int takes(item, ok: >= 0) q_add(void *owned item);
void *?owned slot;
int n_items;
"""
ST_START = "int f(void)\n{\n  void *?owned it = malloc(4);\n  if (!it)\n    return -1;\n"


def _st_diags(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(ST_PRELUDE + body)
    proc = subprocess.run(
        [str(TCC), "-ccompat", "-Wlifetime", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stderr
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] == "warning" and "prototype" not in parts[2]:
            out.append((int(parts[0].rsplit(":", 1)[1]) - ST_PRELUDE.count("\n"), parts[2]))
    return out


ST_CLEAN = {
    "ok0_truth_test": ST_START + "  if (q_push(move(it)))\n  {\n    free(it);\n    return -1;\n  }\n  return 0;\n}\n",
    "ok0_ne_zero": ST_START + "  if (q_push(move(it)) != 0)\n  {\n    free(it);\n    return -1;\n  }\n  return 0;\n}\n",
    "okge_through_local": ST_START + "  int r = q_add(move(it));\n  if (r < 0)\n  {\n    free(it);\n    return r;\n  }\n"
    "  return r;\n}\n",
    "okge_ge_test": ST_START + "  if (q_add(move(it)) >= 0)\n    return 0;\n  free(it);\n  return -1;\n}\n",
    "callee_constants": "int takes(item, ok: 0) k(void *owned item)\n{\n  if (slot)\n    return -16;\n"
    "  slot = move(item);\n  return 0;\n}\n",
    "callee_tested_status": "int takes(item, ok: >= 0) k(void *owned item)\n{\n  int r = helper();\n  if (r < 0)\n"
    "    return r;\n  slot = move(item);\n  return 3;\n}\n",
    "callee_forwards": "int takes(item, ok: 0) k(void *owned item)\n{\n  return q_push(move(item));\n}\n",
    "callee_forwards_local": "int takes(item, ok: 0) k(void *owned item)\n{\n  int r = q_push(move(item));\n"
    "  return r;\n}\n",
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(ST_CLEAN))
def test_status_clean(tmp_path, name, opt):
    assert _st_diags(tmp_path, ST_CLEAN[name], opt) == []


UNKNOWN = "returns a status that may be ok or a failure here: takes(item, ok: {}) cannot tell whether it took 'item'"
ST_BAD = {
    "failure_path_leaks": (ST_START + "  if (q_push(move(it)) != 0)\n    return -1;\n  return 0;\n}\n", 7,
                           "'it' leaks: it still owns memory at return"),
    "callee_frees_on_failure": (
        "int takes(item, ok: 0) k(void *owned item)\n{\n  if (slot)\n  {\n    free(item);\n    return -16;\n  }\n"
        "  slot = move(item);\n  return 0;\n}\n",
        6,
        "'k' returns a failure but 'item' was freed: takes(item) leaves it to the caller",
    ),
    "callee_count_not_known": (
        "int takes(item, ok: >= 0) k(void *owned item)\n{\n  slot = move(item);\n  return n_items;\n}\n",
        4,
        "'k' " + UNKNOWN.format(">= 0"),
    ),
    "callee_forwards_other_convention": (
        "int takes(item, ok: >= 0) k(void *owned item)\n{\n  return q_push(move(item));\n}\n",
        3,
        "'k' " + UNKNOWN.format(">= 0"),
    ),
}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("name", sorted(ST_BAD))
def test_status_reported(tmp_path, name, opt):
    body, line, msg = ST_BAD[name]
    assert any(l == line and m.startswith(msg) for l, m in _st_diags(tmp_path, body, opt)), _st_diags(tmp_path, body, opt)


@pytest.mark.parametrize("opt", LEVELS)
def test_status_used_after_ok(tmp_path, opt):
    body = ST_START + "  if (q_add(move(it)) < 0)\n  {\n    free(it);\n    return -1;\n  }\n  use(it);\n  return 0;\n}\n"
    assert any(l == 11 and m.startswith("'it' is used after it was") for l, m in _st_diags(tmp_path, body, opt))


ST_ERRORS = {
    "no_ok": ("int takes(item) f(void *owned item);",
              "takes(item): an int status says which value means item was taken: takes(item, ok: 0) or takes(item, ok: >= 0)"),
    "ok_on_unsigned": ("unsigned takes(item, ok: 0) f(void *owned item);", "takes(item, ok: ...): the result must be an int status"),
    "bad_value": ("int takes(item, ok: 1) f(void *owned item);", "0 (takes(p, ok: 0)) or >= 0 (takes(p, ok: >= 0))"),
    "redeclared": ("int takes(item, ok: 0) f(void *owned item);\nint takes(item, ok: >= 0) f(void *owned item);",
                   "which status means it was taken"),
}


@pytest.mark.parametrize("name", sorted(ST_ERRORS))
def test_status_errors(tmp_path, name):
    decl, msg = ST_ERRORS[name]
    src = tmp_path / "t.c"
    src.write_text("#pragma yasc\n" + decl + "\n")
    proc = subprocess.run([str(TCC), "-ccompat", "-c", str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    assert proc.returncode != 0 and msg in proc.stderr, proc.stderr
