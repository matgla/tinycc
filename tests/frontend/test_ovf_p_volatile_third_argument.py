"""__builtin_*_overflow_p evaluates its third argument: a volatile object named there is read.

Only its type is used, but gcc still performs the access; the front end popped
the unloaded lvalue.
"""

import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """
volatile int v; volatile long long w;
int f(int a, int b) { return __builtin_add_overflow_p(a, b, v); }
int g(int a, int b) { return __builtin_add_overflow_p(a, b, w); }
int h(int a, int b) { return __builtin_add_overflow_p(a, b, *(volatile int *)0x40000000); }
int plain(int a, int b) { int x = 0; return __builtin_add_overflow_p(a, b, x); }
"""


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def body(tcc, tmp_path, level, name):
    src, obj = tmp_path / "t.c", tmp_path / "t.o"
    src.write_text(SOURCE)
    r = subprocess.run([tcc, "-ccompat", level, "-fno-pic", "-nostdlib", "-c", str(src), "-o", str(obj)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    dump = subprocess.run(["arm-none-eabi-objdump", "-d", str(obj)], capture_output=True, text=True, check=True).stdout
    out, on = [], False
    for line in dump.splitlines():
        if line.endswith(f"<{name}>:"):
            on = True
        elif line.endswith(">:") and on:
            break
        elif on:
            out.append(line)
    return "\n".join(out)


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
@pytest.mark.parametrize("name", ["f", "g", "h"])
def test_volatile_third_argument_is_read(tcc, tmp_path, level, name):
    text = body(tcc, tmp_path, level, name)
    assert "ldr" in text, text


@pytest.mark.parametrize("level", ["-O1", "-O2"])
def test_plain_third_argument_is_not_read(tcc, tmp_path, level):
    assert "ldr" not in body(tcc, tmp_path, level, "plain")
