"""A function after odd-sized data in .text (bug_func_after_odd_text_data.c).

It started at an odd address: its symbol, address + 1, came out even (no Thumb
bit) and a program linked from the object ran the code one byte off (YasOS,
where the functions share one .text).
"""
import subprocess

import pytest

from test_codegen_asm import ROOT, TCC

SRC = ROOT / "tests/ir_tests/bug_func_after_odd_text_data.c"


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_function_starts_on_a_halfword(opt, tmp_path):
    obj = tmp_path / "a.o"
    subprocess.run([str(TCC), opt, "-w", "-c", str(SRC), "-o", str(obj)], check=True)
    syms = subprocess.run(["arm-none-eabi-readelf", "-sW", str(obj)], check=True,
                          capture_output=True, text=True).stdout
    values = {f[7]: int(f[1], 16) for f in (line.split() for line in syms.splitlines())
              if len(f) == 8 and f[3] == "FUNC" and f[6] != "UND"}
    assert set(values) >= {"rd", "main"}, syms
    assert all(v & 1 for v in values.values()), values
