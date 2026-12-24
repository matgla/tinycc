"""A 64-bit stack argument is read by one LDRD, not by one for each half.  A
half's load kept the type INT64 and took a scratch for the word nobody asked
for; in PIC code (r9 is taken) that scratch was `push {lr}`, and the LDRD
behind it read at the offset from before the push.
bug_stack_arg_half_read_as_pair.c runs the values.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
TCC = HERE.parents[1] / "armv8m-tcc"
OBJDUMP = shutil.which("arm-none-eabi-objdump")

pytestmark = pytest.mark.skipif(not TCC.exists() or not OBJDUMP, reason="needs armv8m-tcc and objdump")


@pytest.mark.parametrize("abi", ["soft", "softfp"])
@pytest.mark.parametrize("level", ["-O1", "-O2"])
def test_one_load_for_each_argument(tmp_path, level, abi):
    source = (HERE / "bug_stack_arg_half_read_as_pair.c").read_text()
    start = source.index("__attribute__((noinline)) long long spilled")
    (tmp_path / "t.c").write_text(source[start:source.index("__attribute__", source.index("return x * 3", start))])
    subprocess.run([str(TCC), "-w", level, f"-mfloat-abi={abi}", "-fpic", "-c", "t.c", "-o", "t.o"], check=True, cwd=tmp_path)
    code = subprocess.run([OBJDUMP, "-d", "t.o"], check=True, capture_output=True, text=True, cwd=tmp_path).stdout
    assert code.count("\tldrd\t") == 3 and "push\t{lr}" not in code, code
