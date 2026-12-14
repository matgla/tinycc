"""yasc: a result whose owner depends on whether a parameter is null --
getcwd(3) / realpath(3) (allocate when the buffer is null, else write into it
and answer with it), tmpnam(3) / ctermid(3) (static storage when null).

PROPOSED contract (not implemented yet: every case below that uses it fails
until it is):

    char *?@(buf ? borrows(buf) : owned(free))
        getcwd(?out char buf[?size], size_t size);

Caller -- the variant is chosen at the call and the compiler must know which:
  * argument `nullptr` (the literal, nothing else) -> the result is
    `char *?owned(free)`: tested, freed, never discarded (`@discard`, `(void)`,
    a bare statement all leak it);
  * an argument the compiler proves non-null (an array, a member array, a
    non-`?` view, a `?` pointer under a test of that same variable) -> the
    result is `char *?borrows(<arg>)`: never freed, never stored in an owned
    pointer, dead when the buffer is;
  * anything else (a `?` parameter / member / inner level not tested, a
    regular-C pointer, `c ? buf : nullptr`, a different alias tested) is an
    error: "cannot prove argument 1 of 'getcwd' ... is not null";
  * a variable that is null is no choice either: "write nullptr for argument 1".
  The receiver says the variant too: an owned result into a view, or a borrow
  into an owned pointer, are the usual errors.

Callee -- the definition is checked against the contract: a return where
`buf` is null must be owned (or null), one where it is not must borrow `buf`
(or be null), one where the compiler cannot tell is an error.

Also here (fails today, independent of the new word): `(void)` drops an owned
result silently, and a borrow of a block-scope array is used after the block.

All compiles use the safe default (no -ccompat): every finding is an error.
"""

import os
import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = Path(os.environ.get("YASC_TEST_TCC", CURRENT_DIR.parent.parent / "armv8m-tcc"))

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
#pragma yasc
typedef unsigned long size_t;
void free(drop void *?owned p);
void *?owned malloc(size_t n);
char *?@(buf ? borrows(buf) : owned(free)) getcwd(?out char buf[?size], size_t size);
void use(char *p);
#pragma tcc c_begin
char *c_buffer(void);
#pragma tcc c_end
"""

# Today's spellings, for the holes that need no new word.
PRELUDE_TODAY = """\
#pragma yasc
typedef unsigned long size_t;
void free(drop void *?owned p);
void *?owned malloc(size_t n);
char *?owned(free) getcwd(?out char buf[?size], size_t size);
char *?borrows(buf) getcwd_buf(?out char buf[?size], size_t size);
void use(char *p);
"""

LEVELS = ["-O0", "-O1", "-O2", "-Os"]


def _diags(tmp_path, prelude, body, opt):
    src = tmp_path / "t.c"
    src.write_text(prelude + body)
    proc = subprocess.run(
        [str(TCC), "-Wno-missing-prototypes", opt, "-c", str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    errors, warnings = [], []
    prelude_lines = prelude.count("\n")
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] == "error":
            # the declarations must be taken as written: an error there (or an
            # implicit declaration after it) is not the finding a case wants
            loc = parts[0].rsplit(":", 1)
            assert not (loc[-1].isdigit() and int(loc[-1]) <= prelude_lines), "prelude rejected:\n" + proc.stderr
            assert "implicit declaration" not in parts[2], proc.stderr
            errors.append(parts[2])
        elif len(parts) == 3 and parts[1] == "warning":
            warnings.append(parts[2])
    return proc, errors, warnings


def _assert_clean(tmp_path, prelude, body, opt):
    proc, errors, warnings = _diags(tmp_path, prelude, body, opt)
    assert proc.returncode == 0 and not errors and not warnings, proc.stderr


def _assert_error(tmp_path, prelude, body, opt, needles):
    proc, errors, _ = _diags(tmp_path, prelude, body, opt)
    assert proc.returncode != 0, "compiled without an error:\n" + proc.stderr
    assert any(all(n in e for n in needles) for e in errors), (
        f"no error with {needles!r}:\n" + proc.stderr)


# --------------------------------------------------------------------------
# caller: the variant the call chose is followed

CALLER_CLEAN = {
    "array": "void f(void) { char buf[64] = undefined; char *?p = getcwd(buf, sizeof buf); if (p) use(p); }\n",
    "array_status_dropped": "void f(void) { char buf[64] = undefined; @discard(getcwd(buf, sizeof buf)); }\n",
    "member_array": "struct s { char name[32]; };\n"
    "void f(inout struct s *x) { char *?p = getcwd(x->name, sizeof x->name); if (p) use(p); }\n",
    "nonnull_param": "void f(?out char b[64]) { char *?p = getcwd(b, 64); if (p) use(p); }\n",
    "maybe_param_tested": "void f(?out char b[?64]) { if (!b) return; char *?p = getcwd(b, 64); if (p) use(p); }\n",
    "nonnull_member": "struct s { char *buf; };\nvoid f(struct s *x) { char *?p = getcwd(x->buf, 16); if (p) use(p); }\n",
    "copy_tested_through_member": "struct s { char *?buf; };\n"
    "void f(struct s *x) { char *?q = x->buf; if (x->buf) { char *?p = getcwd(q, 16); if (p) use(p); } }\n",
    "maybe_member_tested": "struct s { char *?buf; };\n"
    "void f(struct s *x) { if (x->buf) { char *?p = getcwd(x->buf, 16); if (p) use(p); } }\n",
    "nonnull_inner_level": "void f(inout char **pp) { char *?p = getcwd(*pp, 16); if (p) use(p); }\n",
    "owned_buffer_tested": "void f(void) { char *?owned m = malloc(64); if (!m) return;\n"
    "  char *?p = getcwd(m, 64); if (p) use(p); free(m); }\n",
    "borrow_returned": "char *?borrows(b) f(?out char b[64]) { return getcwd(b, 64); }\n",
    "alloc": "void f(void) { char *?owned p = getcwd(nullptr, 0); if (p) use(p); free(p); }\n",
    "alloc_sized": "void f(void) { char *?owned p = getcwd(nullptr, 128); if (p) use(p); free(p); }\n",
    "alloc_defer": "void f(void) { char *?owned p = getcwd(nullptr, 0); defer free(p); if (p) use(p); }\n",
    "alloc_returned": "char *?owned f(void) { return getcwd(nullptr, 0); }\n",
    "alloc_to_out_param": "void f(out char *?owned *res) { *res = getcwd(nullptr, 0); }\n",
}


@pytest.mark.parametrize("name", sorted(CALLER_CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_caller_clean(tmp_path, name, opt):
    _assert_clean(tmp_path, PRELUDE, CALLER_CLEAN[name], opt)


UNPROVEN = ["cannot prove argument 1 of 'getcwd'"]

CALLER_BAD = {
    # -- the buffer may be null: the call could allocate behind the caller's back
    "maybe_param": ("void f(?out char b[?64]) { char *?p = getcwd(b, 64); if (p) use(p); }\n", UNPROVEN + ["'b'"]),
    "maybe_member": ("struct s { char *?buf; };\nvoid f(struct s *x) { char *?p = getcwd(x->buf, 16); if (p) use(p); }\n",
                     UNPROVEN),
    "maybe_inner_level": ("void f(inout char *?*pp) { char *?p = getcwd(*pp, 16); if (p) use(p); }\n", UNPROVEN),
    "nested_context": ("struct ctx { char *?buf; size_t n; };\n"
                       "void f(struct ctx *c) { char *?p = getcwd(c->buf, c->n); if (p) use(p); }\n", UNPROVEN),
    "owned_buffer_untested": ("void f(void) { char *?owned m = malloc(64);\n"
                              "  char *?p = getcwd(m, 64); if (p) use(p); free(m); }\n", UNPROVEN + ["'m'"]),
    "conditional": ("void f(int c) { char buf[64] = undefined; char *?p = getcwd(c ? buf : nullptr, 64);\n"
                    "  if (p) use(p); }\n", UNPROVEN),
    "regular_c_pointer": ("void f(void) { char *?p = getcwd(c_buffer(), 16); if (p) use(p); }\n", UNPROVEN),
    # a copy, then the member may change (a call writes through x): testing
    # the member says nothing about the copy (a copy tested right after the
    # read is proven: the same value)
    "other_alias_tested": ("struct s { char *?buf; };\nvoid touch(inout struct s *x);\n"
                           "void f(inout struct s *x) { char *?q = x->buf; touch(x); if (x->buf) {\n"
                           "  char *?p = getcwd(q, 16); if (p) use(p); } }\n", UNPROVEN + ["'q'"]),
    # tested, then given a value that may be null again
    "retested_then_reassigned": ("struct s { char *?buf; char *?alt; };\n"
                                 "void f(struct s *x) { char *?q = x->buf; if (!q) return; q = x->alt;\n"
                                 "  char *?p = getcwd(q, 16); if (p) use(p); }\n", UNPROVEN + ["'q'"]),
    # -- null, but not the literal: the allocating form is chosen in writing
    "null_variable": ("void f(void) { char *?n = nullptr; char *?owned p = getcwd(n, 0); free(p); }\n",
                      ["write nullptr for argument 1"]),
    # -- buffer form: the result is a borrow
    "borrow_freed": ("void f(void) { char buf[64] = undefined; char *?p = getcwd(buf, 64); free(p); }\n",
                     ["owns nothing"]),
    "borrow_into_owned": ("void f(void) { char buf[64] = undefined; char *?owned p = getcwd(buf, 64); free(p); }\n",
                          ["owns nothing"]),
    "borrow_outlives_buffer": ("char *?borrows(static) f(void) { char buf[64] = undefined; return getcwd(buf, 64); }\n",
                               ["address of a local variable"]),
    "borrow_after_block": ("void f(void) { char *?q = nullptr; { char buf[64] = undefined; q = getcwd(buf, 64); }\n"
                           "  if (q) use(q); }\n", ["'q'", "'buf'", "scope"]),
    # -- allocating form: the result is owned
    "alloc_into_view": ("void f(void) { char *?p = getcwd(nullptr, 0); if (p) use(p); }\n",
                        ["an owned result is stored in a pointer that owns nothing"]),
    "alloc_leak": ("void f(void) { char *?owned p = getcwd(nullptr, 0); if (p) use(p); }\n", ["'p' leaks"]),
    "alloc_leak_on_one_path": ("void f(int c) { char *?owned p = getcwd(nullptr, 0); if (c) return; free(p); }\n",
                               ["'p' leaks"]),
    "alloc_discard": ("void f(void) { @discard(getcwd(nullptr, 0)); }\n", ["an owned result is discarded"]),
    "alloc_void_cast": ("void f(void) { (void)getcwd(nullptr, 0); }\n", ["an owned result is discarded"]),
    "alloc_statement": ("void f(void) { getcwd(nullptr, 0); }\n", ["an owned result is discarded"]),
    "alloc_untested_use": ("void f(void) { char *?owned p = getcwd(nullptr, 0); use(p); free(p); }\n",
                           ["may be null"]),
    "alloc_freed_twice": ("void f(void) { char *?owned p = getcwd(nullptr, 0); free(p); free(p); }\n",
                          ["freed twice"]),
}


@pytest.mark.parametrize("name", sorted(CALLER_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_caller_bad(tmp_path, name, opt):
    body, needles = CALLER_BAD[name]
    _assert_error(tmp_path, PRELUDE, body, opt, needles)


# --------------------------------------------------------------------------
# callee: the definition answers the way the contract says

CONTRACT = "char *?@(buf ? borrows(buf) : owned(free)) g(?out char buf[?size], size_t size)"

CALLEE_CLEAN = {
    "both_forms": CONTRACT + " {\n  if (!buf) return malloc(size);\n  buf[0] = 0;\n  return buf;\n}\n",
    "both_fail": CONTRACT + " {\n  if (!buf) return nullptr;\n  if (size == 0) return nullptr;\n"
    "  buf[0] = 0;\n  return buf;\n}\n",
    "alloc_then_fill": CONTRACT + " {\n  if (buf) { buf[0] = 0; return buf; }\n"
    "  char *?owned m = malloc(size ? size : 64);\n  if (!m) return nullptr;\n  m[0] = 0;\n  return m;\n}\n",
    # a null buf returned where it is null is a failure, not a borrow
    "null_buf_returned": CONTRACT + " {\n  if (buf) buf[0] = 0;\n  return buf;\n}\n",
    # handing the same parameter on to the same contract keeps it
    "forwarded": CONTRACT + " {\n  return getcwd(buf, size);\n}\n",
}


@pytest.mark.parametrize("name", sorted(CALLEE_CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_callee_clean(tmp_path, name, opt):
    _assert_clean(tmp_path, PRELUDE, CALLEE_CLEAN[name], opt)


CALLEE_BAD = {
    "alloc_where_buffer_given": (CONTRACT + " {\n  if (buf) return malloc(size);\n  return nullptr;\n}\n",
                                 ["the result must borrow 'buf'"]),
    "static_where_buffer_given": (CONTRACT + " {\n  static char s[4];\n  if (buf) return s;\n"
                                  "  return malloc(size);\n}\n", ["the result must borrow 'buf'"]),
    "borrow_where_null": (CONTRACT + " {\n  static char s[4];\n  if (!buf) return s;\n  return buf;\n}\n",
                          ["the result must be owned"]),
    "untested": (CONTRACT + " {\n  return malloc(size);\n}\n", ["test 'buf'"]),
    "leak_on_null_path": (CONTRACT + " {\n  if (!buf) { char *?owned m = malloc(size); return nullptr; }\n"
                          "  return buf;\n}\n", ["'m' leaks"]),
    # a buffer the caller passed is not the callee's to free
    "frees_buffer": (CONTRACT + " {\n  if (buf) { free(buf); return nullptr; }\n  return malloc(size);\n}\n",
                     ["owns nothing"]),
}


@pytest.mark.parametrize("name", sorted(CALLEE_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_callee_bad(tmp_path, name, opt):
    body, needles = CALLEE_BAD[name]
    _assert_error(tmp_path, PRELUDE, body, opt, needles)


def test_contract_names_a_parameter(tmp_path):
    """the condition names one of the function's pointer parameters"""
    body = "char *?@(nope ? borrows(buf) : owned(free)) h(?out char buf[?n], size_t n);\n"
    _assert_error(tmp_path, PRELUDE, body, "-O0", ["'nope'"])


def test_contract_parameter_may_be_null(tmp_path):
    """a parameter that cannot be null leaves one form: the word is pointless"""
    body = "char *?@(buf ? borrows(buf) : owned(free)) h(?out char buf[n], size_t n);\n"
    _assert_error(tmp_path, PRELUDE, body, "-O0", ["'buf'", "?"])


def test_redeclaration_must_match(tmp_path):
    body = "char *?owned(free) getcwd(?out char buf[?size], size_t size);\n"
    _assert_error(tmp_path, PRELUDE, body, "-O0", ["getcwd"])


# --------------------------------------------------------------------------
# holes that need no new word (fail today)

def test_today_void_cast_drops_an_owned_result(tmp_path):
    """`(void)` is no way out of a leak (`@discard` already is not)"""
    for body in ("void f(void) { (void)malloc(4); }\n", "void f(void) { (void)getcwd(nullptr, 0); }\n"):
        _assert_error(tmp_path, PRELUDE_TODAY, body, "-O1", ["an owned result is discarded"])


def test_today_discard_still_reports(tmp_path):
    _assert_error(tmp_path, PRELUDE_TODAY, "void f(void) { @discard(malloc(4)); }\n", "-O1",
                  ["an owned result is discarded"])


@pytest.mark.parametrize("opt", LEVELS)
def test_today_borrow_of_block_array_after_block(tmp_path, opt):
    """a pointer into an array whose block ended is dangling, directly or
    through a borrowing result"""
    for body in ("void f(void) { char *?q = nullptr; { char buf[8] = undefined; buf[0] = 0; q = buf; }\n"
                 "  if (q) use(q); }\n",
                 "void f(void) { char *?q = nullptr; { char buf[64] = undefined; q = getcwd_buf(buf, 64); }\n"
                 "  if (q) use(q); }\n"):
        _assert_error(tmp_path, PRELUDE_TODAY, body, opt, ["'q'", "'buf'", "scope"])


# --------------------------------------------------------------------------
# regular C: the C header loses the word, the buffer is written, no dealloc

def test_c_header(tmp_path):
    inc = tmp_path / "inc"
    (inc / "yasc").mkdir(parents=True)
    (inc / "sys").mkdir()
    (inc / "sys" / "_attrs.h").write_text("#pragma once\n")
    (inc / "yasc" / "u.h").write_text(
        "#pragma yasc\n#pragma once\ntypedef unsigned long size_t;\n"
        "char *?@(buf ? borrows(buf) : owned(free)) getcwd(?out char buf[?size], size_t size);\n")
    proc = subprocess.run([str(TCC), "-yasc-c-header", "yasc/u.h"], cwd=inc, capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    out = proc.stdout.replace("( ", "(")  # `?out` leaves its space (test_yasc_maybe_out)
    assert "char *getcwd(char *buf, size_t size) __yl_access(write_only, 1, 2);" in out, proc.stdout
    assert "dealloc" not in proc.stdout and "borrows" not in proc.stdout, proc.stdout


# --------------------------------------------------------------------------
# static storage for a null one (tmpnam, ctermid)

TMPNAM = "char *?@(s ? borrows(s) : borrows(static)) tmpn(?out char s[?20]);\n"

STATIC_CLEAN = {
    "static_form": "void f(void) { char *?p = tmpn(nullptr); if (p) use(p); }\n",
    "buffer_form": "void f(void) { char b[20] = undefined; char *?p = tmpn(b); if (p) use(p); }\n",
    "definition": "char *?@(s ? borrows(s) : borrows(static)) tm2(?out char s[?20]) {\n"
    "  static char own[20];\n  if (!s) { own[0] = 0; return own; }\n  s[0] = 0;\n  return s;\n}\n",
}


@pytest.mark.parametrize("name", sorted(STATIC_CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_static_clean(tmp_path, name, opt):
    _assert_clean(tmp_path, PRELUDE + TMPNAM, STATIC_CLEAN[name], opt)


STATIC_BAD = {
    "static_freed": ("void f(void) { char *?p = tmpn(nullptr); free(p); }\n", ["owns nothing"]),
    "buffer_outlives": ("char *?borrows(static) f(void) { char b[20] = undefined; return tmpn(b); }\n",
                        ["address of a local variable"]),
    "maybe_buffer": ("void f(?out char b[?20]) { char *?p = tmpn(b); if (p) use(p); }\n", UNPROVEN[:0] +
                     ["cannot prove argument 1 of 'tmpn'"]),
    "static_where_buffer_given": ("char *?@(s ? borrows(s) : borrows(static)) tm3(?out char s[?20]) {\n"
                                  "  static char own[20];\n  if (s) return own;\n  return s;\n}\n",
                                  ["the result must borrow 's'"]),
}


@pytest.mark.parametrize("name", sorted(STATIC_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_static_bad(tmp_path, name, opt):
    body, needles = STATIC_BAD[name]
    _assert_error(tmp_path, PRELUDE + TMPNAM, body, opt, needles)


# --------------------------------------------------------------------------
# forwarding the choosing parameter: only `return f(buf, ...)` as it is

FWD_BAD = {
    # kept in an owned variable: it may be the caller's buffer
    "kept": (CONTRACT + " {\n  char *?owned r = getcwd(buf, size);\n  return r;\n}\n", ["returns it as it is"]),
    "freed": (CONTRACT + " {\n  free(getcwd(buf, size));\n  return nullptr;\n}\n", ["returns it as it is"]),
    # another answer for a null one
    "static_contract": ("char *?@(s ? borrows(s) : borrows(static)) h(?out char s[?20]) {\n"
                        "  return getcwd(s, 20);\n}\n", ["answers a null one with another result"]),
}


@pytest.mark.parametrize("name", sorted(FWD_BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_forward_bad(tmp_path, name, opt):
    body, needles = FWD_BAD[name]
    _assert_error(tmp_path, PRELUDE, body, opt, needles)


# --------------------------------------------------------------------------
# @discard before a declaration: its result may be dropped (printf's count),
# never one whose loss loses something

DISCARD_PRELUDE = PRELUDE_TODAY + "@discard int say(char *s);\nint count(char *s);\n"


@pytest.mark.parametrize("opt", LEVELS)
def test_discard_declared_result_dropped(tmp_path, opt):
    _assert_clean(tmp_path, DISCARD_PRELUDE,
                  "void f(void) { say(\"x\"); int n = say(\"y\"); @discard(n); @discard(say(\"z\")); }\n", opt)


def test_discard_others_still_asked(tmp_path):
    proc, errors, warnings = _diags(tmp_path, DISCARD_PRELUDE, "void f(void) { count(\"x\"); }\n", "-O1")
    assert any("ignoring return value of 'count'" in w for w in warnings), proc.stderr


DISCARD_BAD = {
    "owned": ("@discard void *?owned m1(unsigned long n);\n", "its result is owned"),
    "owned_handle": ("@discard int owned(close) o1(void);\n", "owned handle"),
    "error_union": ("@discard !int e1(void);\n", "error union"),
    "takes_status": ("@discard int takes(item, ok: 0) q_push(void *owned item);\n", "took a parameter"),
    "chooses": ("@discard char *?@(b ? borrows(b) : owned(free)) gc2(?out char b[?n], size_t n);\n",
                "its result is owned"),
    "nodiscard": ("@discard __attribute__((warn_unused_result)) int w1(void);\n", "warn_unused_result"),
    "variable": ("@discard int g;\n", "goes on a function"),
}


@pytest.mark.parametrize("name", sorted(DISCARD_BAD))
def test_discard_declared_refused(tmp_path, name):
    body, needle = DISCARD_BAD[name]
    _assert_error(tmp_path, PRELUDE_TODAY, body, "-O0", ["'@discard'", needle])


def test_discard_left_out_of_the_c_header(tmp_path):
    inc = tmp_path / "inc"
    (inc / "yasc").mkdir(parents=True)
    (inc / "sys").mkdir()
    (inc / "sys" / "_attrs.h").write_text("#pragma once\n")
    (inc / "yasc" / "u.h").write_text("#pragma yasc\n#pragma once\n@discard int say(char *s);\n")
    proc = subprocess.run([str(TCC), "-yasc-c-header", "yasc/u.h"], cwd=inc, capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    assert "int say(const char *s) __yl_nonnull(1);" in proc.stdout and "discard" not in proc.stdout.split("#else", 1)[1], proc.stdout


# --------------------------------------------------------------------------
# modules: the words travel in the interface (.ymi), the C header drops them

MODULE = """\
module m;
#define __yl_discard __attribute__((__yasc_discard__))
export public {
  @discard int say(char *s);
  int count(char *s);
  char *?@(buf ? borrows(buf) : owned(free)) gw(?out char buf[?n], unsigned long n);
#pragma tcc c_begin
  int cprint(const char *s) __attribute__((__nonnull__(1))) __yl_discard;
#pragma tcc c_end
}
"""

USER = """\
import m;
void free(drop void *?owned p);
void use(char *p);
void f(void) {
  m.say("x");
  m.cprint("y");
  char b[16] = undefined;
  char *?p = m.gw(b, sizeof b);
  if (p) use(p);
  char *?owned q = m.gw(nullptr, 0);
  if (q) use(q);
  free(q);
}
"""


def _module(tmp_path):
    (tmp_path / "inc").mkdir()
    (tmp_path / "m.yc").write_text(MODULE)
    proc = subprocess.run([str(TCC), "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path}",
                           f"-fmodule-header={tmp_path / 'inc'}", "-c", str(tmp_path / "m.yc"), "-o",
                           str(tmp_path / "m.o")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    return proc


def _user(tmp_path, body):
    (tmp_path / "u.yc").write_text(body)
    return subprocess.run([str(TCC), "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path}", "-c",
                           str(tmp_path / "u.yc"), "-o", str(tmp_path / "u.o")], capture_output=True, text=True)


def test_module_interface_carries_the_words(tmp_path):
    _module(tmp_path)
    proc = _user(tmp_path, USER)
    assert proc.returncode == 0 and "warning" not in proc.stderr, proc.stderr


def test_module_interface_still_checks(tmp_path):
    _module(tmp_path)
    proc = _user(tmp_path, "import m;\nvoid f(?out char b[?8]) { m.count(\"x\");\n"
                 "  char *?p = m.gw(b, 8); @discard(p); }\n")
    assert "ignoring return value of 'm.count'" in proc.stderr, proc.stderr
    assert "cannot prove argument 1 of 'm.gw'" in proc.stderr or "cannot prove argument 1 of 'gw'" in proc.stderr, \
        proc.stderr


def test_module_c_header_drops_the_words(tmp_path):
    _module(tmp_path)
    h = (tmp_path / "inc" / "m.h").read_text()
    c_part = h.split("#else", 1)[1]
    for gone in ("discard", "borrows", "owned", "?", "@"):
        assert gone not in c_part, h
    assert "int cprint(const char * s) __attribute__((__nonnull__(1)));" in c_part, h
    assert "char * gw(char buf[], unsigned long n);" in c_part, h


# --------------------------------------------------------------------------
# a result's ownership must be written, and every return must match it:
# nothing owned leaves through a result that does not say owned, nothing
# borrowed through one that says owned or borrows from something else

RESULT_PRELUDE = PRELUDE + """\
int ?owned(close) open(char *path, int flags);
int close(int drop ?owned(close) fd);
struct box { char *?owned buf; };
#pragma tcc c_begin
char *c_dup(const char *s);
char *c_find(char *s);
#pragma tcc c_end
"""

PLAIN = "plain pointer in yasc: say owned or view for the result"
OWNED_INTO_VIEW = "an owned result is stored in a pointer that owns nothing"
VIEW_INTO_OWNED = "a pointer that owns nothing is stored in an owned pointer"
VIEW_ESCAPES = "it cannot leave the function"
CONTRACT_DIFF = "is declared again with another yasc contract"

RESULT_BAD = {
    # no word on the result at all, whatever is returned
    "plain_returns_owned": ("char *f(void) { return malloc(4); }\n", PLAIN),
    "plain_maybe_returns_owned": ("char *?f(void) { return malloc(4); }\n", PLAIN),
    "plain_returns_static": ("char *?f(void) { static char s[4]; return s; }\n", PLAIN),
    "plain_with_view_param": ("char *?f(char *s) { if (!s[0]) return malloc(4); return s; }\n", PLAIN),
    "plain_void_pointer": ("void *f(void) { return malloc(4); }\n", PLAIN),
    "plain_returns_member": ("char *?f(struct box *b) { return move(b->buf); }\n", PLAIN),
    # owned out through a view
    "static_returns_owned": ("char *?borrows(static) f(void) { return malloc(4); }\n", OWNED_INTO_VIEW),
    "static_returns_owned_local": ("char *?borrows(static) f(void) { char *?owned m = malloc(4); return m; }\n",
                                   "'m' leaks"),
    "static_returns_getcwd_alloc": ("char *?borrows(static) f(void) { return getcwd(nullptr, 0); }\n",
                                    OWNED_INTO_VIEW),
    "view_member_gets_owned": ("struct v { char *?p; };\nstruct v f(void) { struct v r = {nullptr};\n"
                               "  r.p = malloc(4); return r; }\n", OWNED_INTO_VIEW),
    "plain_int_returns_handle": ("int f(void) { return open(\"x\", 0); }\n", "an owned result is stored in an int"),
    # a borrow out through owned
    "owned_returns_param": ("char *?owned f(char *s) { return s; }\n", "owns nothing"),
    "owned_returns_static": ("char *?owned f(void) { static char s[4]; return s; }\n", VIEW_INTO_OWNED),
    "owned_returns_local": ("char *?owned f(void) { char b[4] = undefined; return b; }\n", VIEW_INTO_OWNED),
    "owned_returns_getcwd_buffer": ("char *?owned f(?out char b[16]) { return getcwd(b, 16); }\n", VIEW_INTO_OWNED),
    "owned_handle_returns_int": ("int ?owned(close) f(int x) { return x; }\n", "an int that owns nothing"),
    # a borrow of something the result does not name
    "borrows_wrong_source": ("char *borrows(a) f(char *a, char *b) { return b; }\n", VIEW_ESCAPES),
    "borrows_static_returns_param": ("char *borrows(static) f(char *a) { return a; }\n", VIEW_ESCAPES),
    # a declaration and its definition say the same
    "redecl_drops_owned": ("char *?owned f(char *s);\nchar *?view f(char *s) { return s; }\n", CONTRACT_DIFF),
    "redecl_adds_owned": ("char *?view f(char *s);\nchar *?owned f(char *s) { return malloc(4); }\n", CONTRACT_DIFF),
    "redecl_changes_source": ("char *borrows(a) f(char *a, char *b);\nchar *borrows(b) f(char *a, char *b) "
                              "{ return b; }\n", CONTRACT_DIFF),
    "redecl_drops_choice": ("char *?owned(free) getcwd(?out char buf[?size], size_t size);\n", CONTRACT_DIFF),
    # regular C says nothing: yasc takes its pointers only with unsafe(...)
    "owned_from_regular_c": ("char *?owned f(char *s) { return c_dup(s); }\n", "write unsafe(...)"),
    "view_from_regular_c": ("char *?borrows(s) f(char *s) { return c_find(s); }\n", "write unsafe(...)"),
}


@pytest.mark.parametrize("name", sorted(RESULT_BAD))
@pytest.mark.parametrize("opt", ["-O0", "-O1"])
def test_result_annotation_enforced(tmp_path, name, opt):
    body, needle = RESULT_BAD[name]
    _assert_error(tmp_path, RESULT_PRELUDE, body, opt, [needle])


# a function pointer to a function whose result a parameter chooses says the
# same, or a buffer's borrow would come back owned (and be freed)
FNPTR_BAD = ("void f(void) {\n  char *?owned (*fp)(?out char buf[?size], size_t size) = getcwd;\n"
             "  char b[8] = undefined;\n  char *?owned p = fp(b, 8);\n  free(p);\n}\n")
FNPTR_CLEAN = {
    "said_on_the_pointer": "void f(void) {\n  char *?@(buf ? borrows(buf) : owned(free)) "
    "(*fp)(?out char buf[?size], size_t size) = getcwd;\n  char b[8] = undefined;\n  char *?p = fp(b, 8);\n"
    "  if (p) use(p);\n  char *?owned q = fp(nullptr, 0);\n  free(q);\n}\n",
    "auto": "void f(void) {\n  auto fp = getcwd;\n  char b[8] = undefined;\n  char *?p = fp(b, 8);\n  if (p) use(p);\n}\n",
}


def test_fnptr_must_say_the_choice(tmp_path):
    _assert_error(tmp_path, PRELUDE, FNPTR_BAD, "-O1", ["chooses the function's result here but not in the pointer"])


@pytest.mark.parametrize("name", sorted(FNPTR_CLEAN))
def test_fnptr_saying_the_choice(tmp_path, name):
    _assert_clean(tmp_path, PRELUDE, FNPTR_CLEAN[name], "-O1")
