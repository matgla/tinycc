"""Back-end faults that do not show in a program's output."""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

from conftest import _find_compiler

ROOT = Path(__file__).parent.parent.parent
OBJDUMP = shutil.which("arm-none-eabi-objdump")

BIG_FRAME = """\
__attribute__((noinline)) int f(volatile int *p, int a, int b) { return p[a] + b; }
__attribute__((noinline)) int g(int i, int j)
{
  volatile int big[800] = {0};
  int s = 0;
  big[0] = i;
  big[600] = j; /* [sp, #2424]: the imm12 form, whose bits looked like a write-back */
  for (int k = 0; k < 4; k++)
    s += big[600] + big[0] + f(big, k, s);
  return s;
}
"""


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
def test_stack_usage_of_a_large_frame_is_static(tcc, tmp_path, opt):
    (tmp_path / "t.c").write_text(BIG_FRAME)
    r = subprocess.run([tcc, "-ccompat", "-w", opt, "-fstack-usage", "-c", "t.c", "-o", "t.o"],
                       capture_output=True, text=True, cwd=tmp_path)
    assert r.returncode == 0, r.stderr
    rows = [l.split("\t") for l in (tmp_path / "t.su").read_text().splitlines()]
    g = [row for row in rows if row[0].endswith(":g")]
    assert g and g[0][2] == "static" and 3200 <= int(g[0][1]) < 3300, rows


@pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump")
@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2"])
def test_d2f_moves_both_words_into_d0(tcc, tmp_path, opt):
    """__aeabi_d2f of the DP library: d0 gets the low and the high word of the argument."""
    src = ROOT / "lib" / "fp" / "arm" / "vfpv5-dp" / "conv.c"
    r = subprocess.run([tcc, "-ccompat", "-w", "-mfpu=fpv5-d16", "-mfloat-abi=soft", opt, f"-I{ROOT / 'include'}",
                        f"-I{ROOT / 'lib' / 'fp'}", "-c", str(src), "-o", "conv.o"],
                       capture_output=True, text=True, cwd=tmp_path)
    assert r.returncode == 0, r.stderr
    d = subprocess.run([OBJDUMP, "-d", "conv.o"], capture_output=True, text=True, cwd=tmp_path).stdout
    body = d.split("<__aeabi_d2f>:")[1].split("\n\n")[0]
    # which word of the argument each register holds, followed to the vmov
    reg, mem = {"r0": "lo", "r1": "hi"}, {}
    for line in body.splitlines():
        ins = line.split("\t", 2)[-1].replace("\t", " ")
        m = re.match(r"vmov d0, (\w+), (\w+)", ins)
        if m:
            assert (reg.get(m[1]), reg.get(m[2])) == ("lo", "hi"), body
            return
        # an int in reg: an offset from sp
        if m := re.match(r"mov(?:\.w)? (\w+), sp", ins):
            reg[m[1]] = 0
        elif m := re.match(r"add(?:s|\.w|w)? (\w+), (\w+), #(\d+)", ins):
            base = 0 if m[2] == "sp" else reg.get(m[2])
            reg[m[1]] = base + int(m[3]) if isinstance(base, int) else None
        elif m := re.match(r"mov(?:\.w)? (\w+), (\w+)", ins):
            reg[m[1]] = reg.get(m[2])
        elif m := re.match(r"strd (\w+), (\w+), \[sp(?:, #(\d+))?\]", ins):
            mem[int(m[3] or 0)], mem[int(m[3] or 0) + 4] = reg.get(m[1]), reg.get(m[2])
        elif m := re.match(r"str(?:\.w)? (\w+), \[sp(?:, #(\d+))?\]", ins):
            mem[int(m[2] or 0)] = reg.get(m[1])
        elif m := re.match(r"ldr(?:\.w)? (\w+), \[(\w+)(?:, #(\d+))?\]", ins):
            base = 0 if m[2] == "sp" else reg.get(m[2])
            reg[m[1]] = mem.get(base + int(m[3] or 0)) if isinstance(base, int) else None
    pytest.fail("no vmov into d0:\n" + body)
