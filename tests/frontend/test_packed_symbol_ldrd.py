"""A 64-bit packed member of a symbol is not 4-byte aligned just because the
symbol's address plus the addend looks so: no LDRD/STRD for it.
"""

import re
import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """
struct __attribute__((packed)) PP { unsigned char c[4]; unsigned long long x; };
extern unsigned char bufa[];
extern unsigned long long g64;
unsigned long long packed_load(void) { return ((struct PP *)bufa)->x; }
void packed_store(unsigned long long v) { ((struct PP *)bufa)->x = v; }
unsigned long long aligned_load(void) { return g64; }
"""


@pytest.mark.parametrize("level", ["-O1", "-O2", "-Os"])
def test_pair_access_needs_proven_alignment(request, tmp_path, level):
    tcc = str(_find_compiler(request.config.getoption("--compiler")).resolve())
    src, obj = tmp_path / "t.c", tmp_path / "t.o"
    src.write_text(SOURCE)
    r = subprocess.run([tcc, "-ccompat", level, "-fno-pie", "-fno-pic", "-mcpu=cortex-m33", "-mthumb", "-c",
                        str(src), "-o", str(obj)], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    dump = subprocess.run(["arm-none-eabi-objdump", "-d", str(obj)], capture_output=True, text=True, check=True).stdout
    parts = re.split(r"(?m)^[0-9a-f]+ <(\w+)>:$", dump)[1:]
    body = dict(zip(parts[::2], parts[1::2]))
    assert "ldrd" not in body["packed_load"], body["packed_load"]
    assert "strd" not in body["packed_store"], body["packed_store"]
    assert "ldrd" in body["aligned_load"], body["aligned_load"]
