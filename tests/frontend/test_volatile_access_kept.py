"""An access to a volatile object is made as written: no pass removes it,
narrows it, or folds the loop it controls.  Read from the disassembly, since a
dropped read changes no output on the test board.
"""

import re
import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """
#include <stdint.h>
extern volatile uint64_t g64;
unsigned r_and64(void) { unsigned t = g64 & 0xff; return t; }
extern volatile int reg;
__attribute__((noinline)) static int one(int a) { return 1; }
int r_constcall(void) { return one(reg); }
void r_vla(int n, int v, volatile int *p) { int vla[n]; vla[0] = v; *p + 1; reg & 4; }
extern volatile float vf;
extern int g;
void r_fcmp(int a) { g = a; if (vf < 1.0f) {} g = a + 1; }
int r_midexit(int *a) {
  volatile int k = 1; volatile int n = 3; int s = 0, i = 0;
  while (1) { if (i >= n) break; s += a[k]; i++; }
  return s;
}
"""


def _functions(request, tmp_path, level):
    tcc = str(_find_compiler(request.config.getoption("--compiler")).resolve())
    src, obj = tmp_path / "t.c", tmp_path / "t.o"
    src.write_text("typedef unsigned long long uint64_t;\n" + SOURCE.replace("#include <stdint.h>\n", ""))
    r = subprocess.run([tcc, "-ccompat", level, "-mcpu=cortex-m33", "-mthumb", "-fno-module-local-calls",
                        "-c", str(src), "-o", str(obj)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    dump = subprocess.run(["arm-none-eabi-objdump", "-d", str(obj)], capture_output=True, text=True, check=True).stdout
    found, name = {}, None
    for line in dump.splitlines():
        m = re.match(r"[0-9a-f]+ <(\w+)>:", line)
        if m:
            name = m.group(1)
            found[name] = []
        elif name and line.count("\t") >= 2:
            found[name].append("\t".join(line.split("\t")[2:]))
    return found


def _loads(body):
    """Data loads; the literal-pool and GOT address loads off pc/r9 are not ones."""
    return [i for i in body if i.startswith("ldr") and "[pc" not in i and "[r9" not in i]


def _wide_load(body):
    return any(i.startswith("ldrd") for i in _loads(body)) or len(_loads(body)) >= 2


CHECKS = {
    "r_and64": _wide_load,
    "r_constcall": lambda body: len(_loads(body)) >= 1,
    "r_vla": lambda body: len(_loads(body)) >= 2,
    "r_fcmp": lambda body: len(_loads(body)) >= 1,
    # `n` bounds the loop, so it stays a loop with one indexed load.
    "r_midexit": lambda body: "\n".join(body).count("[r0, ") <= 1,
}


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
@pytest.mark.parametrize("function", sorted(CHECKS))
def test_volatile_reads_stay(request, tmp_path, level, function):
    body = _functions(request, tmp_path, level)[function]
    assert CHECKS[function](body), body
