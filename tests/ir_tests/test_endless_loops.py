"""Which loops may be deleted when nothing reads what they compute (C11 6.8.5p6): an iteration statement whose
controlling expression is not a constant may be assumed to end; `while (1)`, `for (;;)`, `do while (1)` and a loop made
of gotos may not, and stay unless the compiler can see that they end."""

import re
import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).resolve().parent.parent.parent / "armv8m-tcc"
pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

# each hangs for n = 0xfffffffe
STAYS = {
    "while1": "int f(unsigned n) { unsigned i = 0; while (1) { i += 4; if (i < n) continue; break; } return 5; }",
    "while1_break": "int f(unsigned n) { unsigned i = 0; while (1) { if (i >= n) break; i += 4; } return 5; }",
    "for_ever": "int f(unsigned n) { unsigned i = 0; for (;;) { i += 4; if (i >= n) break; } return 5; }",
    "for_const": "int f(unsigned n) { unsigned i = 0; for (; 1; i += 4) if (i >= n) break; return 5; }",
    "do_while1": "int f(unsigned n) { unsigned i = 0; do { i += 4; if (i >= n) return 5; } while (1); }",
    "goto_loop": "int f(unsigned n) { unsigned i = 0; L: i += 4; if (i < n) goto L; return 5; }",
    "goto_rotated": "int out; int f(unsigned n) { int a = 3; unsigned i = 0; if (0 < n) { L: a = 7; i += 4;"
                    " if (i < n) goto L; } out = n; return a; }",
    "void": "void f(unsigned n) { unsigned i = 0; while (1) { i += 4; if (i >= n) break; } }",
    "inlined": "static inline int g(unsigned n) { unsigned i = 0; while (1) { i += 4; if (i >= n) break; } return 5; }\n"
               "int f(unsigned n) { return g(n); }",
    "local_array": "int f(unsigned n) { int a[4]; unsigned i = 0; while (1) { a[i & 3] = i; i += 4; if (i >= n) break; }"
                   " return 5; }",
}
GOES = {
    "for": "int f(unsigned n) { for (unsigned i = 0; i < n; i += 4) ; return 5; }",
    "while": "int f(unsigned n) { unsigned i = 0; while (i < n) i += 4; return 5; }",
    "do_while": "int f(unsigned n) { unsigned i = 0; do i += 4; while (i < n); return 5; }",
    "do_while0": "int f(unsigned n) { unsigned i = 0; do { for (; i < n; i += 4) ; } while (0); return 5; }",
}


def loops(tmp_path, src, level):
    (tmp_path / "t.c").write_text(src + "\n")
    subprocess.run([str(TCC), "-ccompat", "-w", level, "-c", str(tmp_path / "t.c"), "-o", str(tmp_path / "t.o")], check=True)
    dis = subprocess.run(["arm-none-eabi-objdump", "-d", "--disassemble=f", str(tmp_path / "t.o")], capture_output=True,
                         text=True, check=True).stdout
    found = re.findall(r"^\s*([0-9a-f]+):\t.*\tb(?!x|l|ic|fi|fc)[a-z.]*\t([0-9a-f]+) <", dis, re.M)
    return [m for m in found if int(m[1], 16) <= int(m[0], 16)], dis


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
@pytest.mark.parametrize("name", STAYS)
def test_stays(tmp_path, name, level):
    back, dis = loops(tmp_path, STAYS[name], level)
    assert back or re.search(r"\tbl?(\.[nw])?\t.*<g>", dis), dis


@pytest.mark.parametrize("level", ["-O1", "-O2", "-Os"])
@pytest.mark.parametrize("name", GOES)
def test_goes(tmp_path, name, level):
    back, dis = loops(tmp_path, GOES[name], level)
    assert not back, dis
