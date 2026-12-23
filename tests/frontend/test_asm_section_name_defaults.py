"""`.section .data.NAME` / `.section .bss.NAME` without a flags string.

GAS derives the defaults from the name: `.data*` is "aw", `.bss*` is "aw" and
NOBITS; `.datafoo` (no '.' after the prefix) has none.  The integrated assembler
opened them read-only PROGBITS, so a writable variable placed there faulted.
"""

import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """
__asm__(".section .data.foo\\n.globl dfoo\\ndfoo: .byte 1\\n"
        ".section .bss.foo\\n.globl bfoo\\nbfoo: .zero 4\\n"
        ".section .datafoo\\n.byte 2\\n"
        ".text\\n");
"""


@pytest.fixture
def sections(request, tmp_path):
    tcc = str(_find_compiler(request.config.getoption("--compiler")).resolve())
    src, obj = tmp_path / "t.c", tmp_path / "t.o"
    src.write_text(SOURCE)
    r = subprocess.run([tcc, "-ccompat", "-c", str(src), "-o", str(obj)], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    dump = subprocess.run(["arm-none-eabi-objdump", "-h", str(obj)], capture_output=True, text=True, check=True).stdout
    lines, found = dump.splitlines(), {}
    for i, line in enumerate(lines):
        words = line.split()
        if len(words) > 2 and words[1].startswith("."):
            found[words[1]] = lines[i + 1].strip()
    return found


def test_data_name_is_writable(sections):
    assert "READONLY" not in sections[".data.foo"], sections


def test_bss_name_is_writable_nobits(sections):
    assert sections[".bss.foo"] == "ALLOC", sections


def test_name_without_dot_has_no_defaults(sections):
    assert "READONLY" in sections[".datafoo"], sections
