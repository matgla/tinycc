"""A constexpr's spelling read back from a buffer on stdin.

Floating/complex and string constexprs keep the source's spelling in their
macro and C header, so tcc reads the declaration's lines back.  An editor
(tools/vscode-yasc) sends its unsaved buffer on stdin, preceded by
`#line 1 "<file>"`: the lines come from what stdin gave, numbered from where
the `#line` put them -- not by opening "<stdin>" or the named file.
"""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SOURCE = """module sp;
#pragma yasc c_header begin
#define SP_SNIPPET 1
#pragma yasc c_header end
export public {
  constexpr float _Complex J = (0.0f + 1.0fi);
  constexpr float _Complex K = J;
  constexpr double HALF = 0.5;
  constexpr char NAME[] = "sp" "x";
}
double sp_half(void) { return HALF; }
"""


def _stdin(text, *flags, cwd):
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-fsyntax-only", "-fmax-errors=0", *flags, "-x", "yc", "-"],
        input=text,
        capture_output=True,
        text=True,
        cwd=cwd,
    )


def test_stdin_buffer(tmp_path):
    proc = _stdin(SOURCE, cwd=tmp_path)
    assert proc.returncode == 0, proc.stderr
    assert "spelling" not in proc.stderr, proc.stderr


@pytest.mark.parametrize("first", [1, 40])
def test_stdin_buffer_after_line_directive(tmp_path, first):
    """The editor's form: the file named does not exist (unsaved), and the
    `#line` numbers the buffer from FIRST."""
    name = tmp_path / "unsaved" / "sp.yc"
    proc = _stdin(f'#line {first} "{name}"\n' + SOURCE, cwd=tmp_path)
    assert proc.returncode == 0, proc.stderr
    assert "spelling" not in proc.stderr, proc.stderr


def test_stdin_buffer_error_names_line(tmp_path):
    """A wrong spelling is still reported, at the #line-numbered line."""
    name = tmp_path / "sp.yc"
    bad = SOURCE.replace("(0.0f + 1.0fi)", "(0.0 + 1.0i)")
    proc = _stdin(f'#line 1 "{name}"\n' + bad, cwd=tmp_path)
    assert proc.returncode != 0
    assert f"{name}:6: error: 'constexpr' constant 'J': its value is" in proc.stderr, proc.stderr


def test_stdin_module_header(tmp_path):
    """-fmodule-header on stdin: the C header gets the spellings and the
    c_header block, read from the buffer."""
    name = tmp_path / "sp.yc"
    inc = tmp_path / "inc"
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}", f"-fmodule-header={inc}", "-x", "yc",
         "-", "-o", str(tmp_path / "sp.o")],
        input=f'#line 1 "{name}"\n' + SOURCE,
        capture_output=True,
        text=True,
        cwd=tmp_path,
    )
    assert proc.returncode == 0, proc.stderr
    header = (inc / "sp.h").read_text()
    assert "(0.0f + 1.0fi)" in header, header
    assert "#define SP_SNIPPET 1" in header, header
