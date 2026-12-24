"""@unimplemented / @deprecated words and @discard (yasc), yasc_unimplemented in C.

What they promise:
  - @unimplemented("why") on a declaration: -Wunimplemented-call says so at
    every call, in yasc and regular C alike (the attribute is checked under
    the name yasc_unimplemented; @deprecated is sugar for the existing
    deprecated one);
  - -Wno-unimplemented-call takes it away;
  - yasc wants every function's result used: a statement that drops one warns
    under -Wunused-result, and @discard(e) or (void)e says it was on purpose;
  - `tcc -yasc-c-header` writes @unimplemented("why") as __yl_unimplemented
    ("why") and includes <sys/_attrs.h>, so the C header keeps the warning.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _compile(tmp_path, body, *flags, name="t.c"):
    src = tmp_path / name
    src.write_text(body)
    obj = tmp_path / "t.o"
    cmd = [str(TCC), "-ccompat", "-c", *flags, str(src), "-o", str(obj)]
    return subprocess.run(cmd, capture_output=True, text=True), obj


def _warns(proc):
    return [line.split(": warning: ", 1)[1] for line in proc.stderr.splitlines() if ": warning: " in line]


@pytest.mark.parametrize(
    "body,warn",
    [
        (
            '#pragma yasc\n@unimplemented("the kernel has no xattr support") int setx(int a);\n'
            "int main(void) { return setx(1); }\n",
            "'setx' is not implemented: the kernel has no xattr support",
        ),
        (
            '__attribute__((yasc_unimplemented("no sockets here"))) int sock_open(int d);\n'
            "int main(void) { return sock_open(1); }\n",
            "'sock_open' is not implemented: no sockets here",
        ),
        (
            '#pragma yasc\n@unimplemented int stub(void);\nint main(void) { return stub(); }\n',
            "'stub' is not implemented",
        ),
    ],
)
def test_unimplemented_warns(tmp_path, body, warn):
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert warn in _warns(proc), proc.stderr
    assert "note: declared here" in proc.stderr


@pytest.mark.parametrize(
    "body",
    [
        '#pragma yasc\n@unimplemented("no xattrs") int setx(int a);\nint main(void) { return setx(1); }\n',
        '__attribute__((yasc_unimplemented("no sockets"))) int sock_open(int d);\nint main(void) { return sock_open(1); }\n',
    ],
)
def test_silenced_by_flag(tmp_path, body):
    proc, _ = _compile(tmp_path, body, "-Wno-unimplemented-call")
    assert proc.returncode == 0, proc.stderr
    assert "not implemented" not in proc.stderr


@pytest.mark.parametrize(
    "decl,use",
    [
        ('@deprecated("use g instead") int f(void);', "int h(void) { return f(); }"),
        ('__attribute__((deprecated("use g instead"))) int f(void);', "int h(void) { return f(); }"),
    ],
)
def test_deprecated_sugar(tmp_path, decl, use):
    body = f"#pragma yasc\n{decl}\n{use}\n"
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert "'f' is deprecated: use g instead" in _warns(proc), proc.stderr


def test_nodiscard_implicit(tmp_path):
    body = (
        "#pragma yasc\n"
        "int g(void);\n"
        "void h(void) { g(); }\n"
    )
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert "ignoring return value of 'g': use it or write @discard(...)" in _warns(proc), proc.stderr


@pytest.mark.parametrize(
    "body",
    [
        # @discard says the value was taken on purpose
        '#pragma yasc\nint g(void);\nvoid h(void) { @discard(g()); }\n',
        # so does the (void) cast
        "#pragma yasc\nint g(void);\nvoid h(void) { (void)g(); }\n",
        # and using the result at all
        "#pragma yasc\nint g(void);\nint h(void) { return g(); }\n",
        # @discard of an expression: the calls inside it are seen as well
        '#pragma yasc\nint g(void);\nvoid h(void) { @discard(g() + g()); }\n',
    ],
)
def test_discard_silent(tmp_path, body):
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert "ignoring return value" not in proc.stderr


def test_expression_words_not_eaten(tmp_path):
    # @min, @max, @src and @discard are expressions: a statement that starts
    # with one is still an expression, no declaration error
    body = "#pragma yasc\nint g(void);\nint h(void) { @discard(g()); return @min(1, 2); }\n"
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert "declaration word" not in proc.stderr


def test_unknown_at_word(tmp_path):
    body = "#pragma yasc\n@unimplementid int f(void);\nint main(void) { return 0; }\n"
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode != 0
    assert any("declaration word" in w for w in _warns(proc) + [l.split(": error: ", 1)[1] for l in proc.stderr.splitlines() if ": error: " in l])


def test_c_header_written(tmp_path):
    yinc = tmp_path / "yasc"
    yinc.mkdir()
    (yinc / "x.h").write_text('#pragma yasc\n@unimplemented("no sockets") int sock_open(int d);\n')
    out = tmp_path / "out.h"
    proc = subprocess.run([str(TCC), "-yasc-c-header", str(yinc / "x.h"), "-o", str(out)],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    text = out.read_text()
    assert '__yl_unimplemented("no sockets") int sock_open(int d);' in text
    assert "#include <sys/_attrs.h>" in text


@pytest.mark.parametrize("word", ['@unimplemented("no catalogs")', "@noreturn"])
def test_c_header_keeps_words_before_c_api_result(tmp_path, word):
    """c_api(...) on the result replaces the result's type only: the @words
    before it stay (they were deleted along with the type)."""
    result = "const char *@(borrows(s), c_api(char *))"
    body = "{ return s; }" if "unimplemented" in word else "{ unused(s); for (;;) {} }"
    src = tmp_path / "um.yc"
    src.write_text(
        f"module um;\nexport public {{\n  {word}\n  {result} get(char *s);\n}}\n"
        f"{result} get(char *s) {body}\n"
    )
    proc = subprocess.run(
        [str(TCC), f"-fmodule-dir={tmp_path / 'm'}", f"-fmodule-header={tmp_path / 'h'}",
         "-fmodule-interface", "-c", str(src), "-o", str(tmp_path / "um.o")],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stderr
    text = (tmp_path / "h" / "um.h").read_text()
    kept = "__yasc_unimplemented(" if "unimplemented" in word else "noreturn"
    line = next(l for l in text.splitlines() if " get(" in l)
    assert kept in line and "char * get(" in line, text
