"""Named sections for const arrays must remain read-only."""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
READELF = shutil.which("arm-none-eabi-readelf")

pytestmark = pytest.mark.skipif(
    READELF is None or not TCC.exists(),
    reason="needs armv8m-tcc and arm-none-eabi-readelf",
)

SOURCE = r"""
struct S { int x; int y; };
__attribute__((section("mytab"), used)) const int tab[4] = {11, 22, 33, 44};
__attribute__((section("myro"), used)) const int r1[4] = {22, 23, 24, 25};
__attribute__((section("mytable"), used)) const int table[8] = {11, 22, 33, 44, 55, 66, 77, 88};
__attribute__((section("sa"), used)) const int arr[2] = {11, 22};
__attribute__((section("ss"), used)) const int sc = 33;
__attribute__((section("st"), used)) const struct S cs = {44, 55};
__attribute__((section("mystruct"), used)) const struct S values[2] = {{1, 2}, {3, 4}};
__attribute__((section("mynested"), used)) const int nested[2][3] = {{1, 2, 3}, {4, 5, 6}};
__attribute__((section("rwset"), used)) int writable[2] = {66, 77};
"""

EXPECTED = {
    "mytab": "A",
    "myro": "A",
    "mytable": "A",
    "sa": "A",
    "ss": "A",
    "st": "A",
    "mystruct": "A",
    "mynested": "A",
    "rwset": "WA",
}


def _section_flags(obj):
    out = subprocess.run(
        [READELF, "-SW", str(obj)], capture_output=True, text=True, check=True
    ).stdout
    flags = {}
    for line in out.splitlines():
        match = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s+(.*)", line)
        if match:
            columns = match.group(2).split()
            if len(columns) >= 6:
                flags[match.group(1)] = columns[5]
    return flags


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_const_array_named_section_flags(tmp_path, opt):
    src = tmp_path / "const_array_sections.c"
    obj = tmp_path / "const_array_sections.o"
    src.write_text(SOURCE)
    proc = subprocess.run(
        [str(TCC), "-ccompat", "-w", "-c", opt, "-o", str(obj), str(src)],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stdout + proc.stderr
    flags = _section_flags(obj)
    actual = {name: flags.get(name) for name in EXPECTED}
    assert actual == EXPECTED, f"{opt}: {actual}"
