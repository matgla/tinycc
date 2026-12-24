"""A naked function's body is its assembly: no "might return no value"."""

import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TCC = ROOT / "armv8m-tcc"

SRC = """int f(void);
__attribute__((naked)) int f(void) { __asm__ volatile("movs r0, #1\\n" "bx lr\\n"); }
"""


@pytest.mark.parametrize("prefix", ["", "#pragma yasc\n#pragma tcc c_begin\n"])
def test_naked_int_function_returns_in_asm(tmp_path, prefix):
    src = tmp_path / "a.c"
    src.write_text(prefix + SRC + ("#pragma tcc c_end\n" if prefix else ""))
    proc = subprocess.run(
        [str(TCC), "-Wall", "-Werror", "-c", str(src), "-o", str(tmp_path / "a.o")],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stderr
