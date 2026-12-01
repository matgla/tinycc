"""A bad `#if` read while a function body is saved (just after its '}')
abandoned the expression with its values still on the value stack, and the
replay that reports it first said "internal compiler error: vstack leak"."""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
@pytest.mark.parametrize("ext", [".c", ".yc"])
def test_bad_if_after_a_body(tmp_path, opt, ext):
    src = tmp_path / ("t" + ext)
    src.write_text("void f(void);\nvoid f(void) {\n}\n\n#if 1 != 0 (1)\n#endif\n")
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", opt, str(src), "-o", str(tmp_path / "t.o")],
                          capture_output=True, text=True)
    assert proc.returncode == 1, (proc.returncode, proc.stderr)
    assert "bad preprocessor expression" in proc.stderr, proc.stderr
    assert "internal compiler error" not in proc.stderr, proc.stderr
