"""A comparison with a constant NaN or infinity folds to a constant; a volatile
operand is still read.

`CSRF == NAN` and `CSRF > INFINITY` are known without the value, but a read of a
volatile register has an effect (SysTick COUNTFLAG clears on read), so the load
has to stay.  gen_opif popped both operands without looking at the other one.
"""

import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """
#define CSRF (*(volatile float *)0xE000E010u)
int vnan(void) { return CSRF == __builtin_nanf(""); }
int vne(void) { return CSRF != __builtin_nanf(""); }
int vinf(void) { return CSRF > __builtin_inff(); }
int vinf2(void) { return __builtin_inff() < CSRF; }
int plain(void) { float x = 1.0f; return x == __builtin_nanf(""); }
"""


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def disassembly(tcc, tmp_path, level):
    src, obj = tmp_path / "t.c", tmp_path / "t.o"
    src.write_text(SOURCE)
    r = subprocess.run([tcc, "-ccompat", level, "-fno-pic", "-nostdlib", "-c", str(src), "-o", str(obj)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    dump = subprocess.run(["arm-none-eabi-objdump", "-d", str(obj)], capture_output=True, text=True, check=True).stdout
    functions, current = {}, None
    for line in dump.splitlines():
        if line.endswith(">:") and "<" in line:
            current = line[line.index("<") + 1:-2]
            functions[current] = []
        elif current:
            functions[current].append(line)
    return functions


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
@pytest.mark.parametrize("name", ["vnan", "vne", "vinf", "vinf2"])
def test_volatile_operand_is_still_read(tcc, tmp_path, level, name):
    body = "\n".join(disassembly(tcc, tmp_path, level)[name])
    assert "ldr" in body or "vldr" in body, body


@pytest.mark.parametrize("level", ["-O0", "-O2"])
def test_plain_operand_needs_no_read(tcc, tmp_path, level):
    body = "\n".join(disassembly(tcc, tmp_path, level)["plain"])
    assert "ldr" not in body, body
