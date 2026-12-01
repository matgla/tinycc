"""@noreturn: yasc's word for a function that never returns.

What it promises:
  - `@noreturn void die(int);` is _Noreturn / __attribute__((noreturn)): a
    function that ends in a call to it needs no return after it (no "might
    return no value" warning), wherever the word stands among the specifiers;
  - in regular C '@noreturn' is no declaration word (an error);
  - `tcc -yasc-c-header` writes it as __yl_noreturn and includes
    <sys/_attrs.h>;
  - a module's C header (-fmodule-header=) gets __attribute__((__noreturn__)),
    and an importer of the module sees the function as noreturn too.
"""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _compile(tmp_path, body, *flags, name="t.c"):
    src = tmp_path / name
    src.write_text(body)
    cmd = [str(TCC), "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")]
    return subprocess.run(cmd, capture_output=True, text=True)


USE = "int f(int x) { if (x) return 1; die(x); }\n"


@pytest.mark.parametrize(
    "decl",
    [
        "@noreturn void die(int c);",
        "void @noreturn die(int c);",
        "extern @noreturn void die(int c);",
        "static inline @noreturn void die(int c) { for (;;) (void)c; }",
    ],
)
def test_noreturn_word(tmp_path, decl):
    proc = _compile(tmp_path, "#pragma yasc\n" + decl + "\n" + USE)
    assert proc.returncode == 0, proc.stderr
    assert "might return no value" not in proc.stderr, proc.stderr


def test_without_word_warns(tmp_path):
    """the check the word silences is real"""
    proc = _compile(tmp_path, "#pragma yasc\nvoid die(int c);\n" + USE)
    assert proc.returncode == 0, proc.stderr
    assert "might return no value" in proc.stderr


def test_not_in_c(tmp_path):
    proc = _compile(tmp_path, "@noreturn void die(int c);\n" + USE)
    assert proc.returncode != 0


def test_c_header(tmp_path):
    yinc = tmp_path / "yasc"
    yinc.mkdir()
    (yinc / "x.h").write_text("#pragma yasc\n@noreturn void die(int c);\n")
    out = tmp_path / "out.h"
    proc = subprocess.run([str(TCC), "-yasc-c-header", str(yinc / "x.h"), "-o", str(out)],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    text = out.read_text()
    assert "__yl_noreturn void die(int c);" in text
    assert "#include <sys/_attrs.h>" in text
    assert "@" not in text.split("#include <sys/_attrs.h>", 1)[1]


def _cc(tmp_path, name, body, *flags):
    src = tmp_path / (name + ".yc")
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}", *flags, str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def test_module(tmp_path):
    proc = _cc(tmp_path, "m", "module m;\nexport public { @noreturn void m_die(int c); }\n"
               "void m_die(int c) { for (;;) (void)c; }\n", f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    text = (tmp_path / "inc" / "m.h").read_text()
    assert "__attribute__((__noreturn__)) void m_die(int c);" in text, text
    assert "@" not in text
    proc = _cc(tmp_path, "u", "import m;\nint f(int x) { if (x) return 1; m.m_die(x); }\n")
    assert proc.returncode == 0, proc.stderr
    assert "might return no value" not in proc.stderr, proc.stderr
