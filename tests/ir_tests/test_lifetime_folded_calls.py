"""-Wlifetime over a call the frontend folds to a constant (-O1+).

try_inline_const_eval turns `one()` (`{ return 1; }`) into a constant above
-O0; a condition on it must not turn its arm off before lifetime.c sees the
raw IR, or the leak on an early return goes unreported at -O1 and up.  The
passes still drop the dead arm afterwards.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
NM = shutil.which("arm-none-eabi-nm")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

LEVELS = ["-O0", "-O1", "-O2", "-Os"]

PRELUDE = """\
#pragma yasc
void *owned malloc(unsigned n);
void free(drop void *?owned p);
int ext(void);
static int one(void)
{
  return 1;
}
static int same(int x)
{
  return x;
}
"""
PRELUDE_LINES = PRELUDE.count("\n")

LEAK = "'p' leaks: it still owns memory at return"


def _compile(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body)
    return subprocess.run(
        [str(TCC), "-Wno-missing-prototypes", "-ccompat", "-Wlifetime", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


def _check(tmp_path, body, *flags):
    proc = _compile(tmp_path, body, *flags)
    assert proc.returncode == 0, proc.stderr
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error", "note"):
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[1], parts[2]))
    return out


def _early_return(cond):
    return f"int f(int k)\n{{\n  char *owned p = malloc(1);\n  if ({cond})\n    return k;\n  free(p);\n  return 0;\n}}\n"


BAD = {
    "ne": (_early_return("one() != 1"), 5),
    "not": (_early_return("!one()"), 5),
    "and": (_early_return("k && one() != 1"), 5),
    "or": (_early_return("one() != 1 || k == 7"), 5),
    "argument": (_early_return("same(2) != 2"), 5),
    "while": ("int f(int k)\n{\n  char *owned p = malloc(1);\n  while (one() != 1)\n    return k;\n  free(p);\n"
              "  return 0;\n}\n", 5),
}

CLEAN = {
    "freed_both_ways": "int f(void)\n{\n  char *owned p = malloc(1);\n  if (one() == 1)\n  {\n    free(p);\n"
    "    return 1;\n  }\n  free(p);\n  return 0;\n}\n",
    "freed_in_dead_arm": "int f(void)\n{\n  char *owned p = malloc(1);\n  if (one() != 1)\n    free(p);\n"
    "  else\n    free(p);\n  return 0;\n}\n",
}


@pytest.mark.parametrize("name", sorted(BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_reported(tmp_path, name, opt):
    body, line = BAD[name]
    assert _check(tmp_path, body, opt) == [(line, "warning", LEAK)]


@pytest.mark.parametrize("name", sorted(CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_clean(tmp_path, name, opt):
    assert _check(tmp_path, CLEAN[name], opt) == []


@pytest.mark.skipif(NM is None, reason="needs arm-none-eabi-nm")
@pytest.mark.parametrize("opt", LEVELS[1:])
def test_dead_arm_still_dropped(tmp_path, opt):
    """The folded call still removes the arm it never takes from the code."""
    body = "int f(void)\n{\n  if (one() != 1)\n    return ext();\n  return 0;\n}\n"
    assert _check(tmp_path, body, opt) == []
    syms = subprocess.run([NM, str(tmp_path / "t.o")], capture_output=True, text=True, check=True).stdout
    assert " ext\n" not in syms, syms

