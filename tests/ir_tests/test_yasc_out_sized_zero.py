"""yasc `out T p[n]`: a return on a path where n is 0 need not write p.

p has n elements, so where n is known to be 0 there is nothing to write:
`if (!n) return 0;`, as strftime has it.  Only a test of the bound itself,
a parameter the body never assigns, says so.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = "#pragma yasc\n"
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]


def _diags(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body)
    proc = subprocess.run(
        [str(TCC), "-Wno-missing-prototypes", "-Wparam-access", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error"):
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


CLEAN = {
    # `?out` stays maybe-out: this is no "every return writes it" (-Wparam-access)
    "maybe_out": "int f(?out char s[?n], unsigned n)\n{\n  if (!n)\n    return 0;\n  if (s)\n    s[0] = 0;\n  return 1;\n}\n",
    "maybe_out_sized": "int f(?out char s[n], unsigned n)\n{\n  if (!n)\n    return 0;\n  s[0] = 0;\n  return 1;\n}\n",
    "not": "int f(out char s[n], unsigned n)\n{\n  if (!n)\n    return 0;\n  s[0] = 0;\n  return 1;\n}\n",
    "equal": "int f(out char s[n], unsigned n)\n{\n  if (n == 0)\n    return 0;\n  s[0] = 0;\n  return 1;\n}\n",
    # the bound declared first, signed, and the test the other way round
    "bound_first": "void f(int n, out int a[n])\n{\n  if (n != 0)\n    a[0] = 1;\n}\n",
    "void_buf": "void f(out void b[n], unsigned n)\n{\n  if (n == 0)\n    return;\n  *cast<ptr(char *)>(b) = 0;\n}\n",
}

NOT_WRITTEN = "'*s' is not written when 'f' returns"

BAD = {
    "other_value": (
        "int f(out char s[n], unsigned n)\n{\n  if (n == 1)\n    return 0;\n  s[0] = 0;\n  return 1;\n}\n",
        [(4, NOT_WRITTEN)],
    ),
    "other_parameter": (
        "int f(out char s[n], unsigned n, unsigned m)\n{\n  if (!m)\n    return 0;\n  s[0] = 0;\n  return n > 0;\n}\n",
        [(4, NOT_WRITTEN)],
    ),
    "bound_assigned": (
        "int f(out char s[n], unsigned n)\n{\n  n = n / 2;\n  if (!n)\n    return 0;\n  s[0] = 0;\n  return 1;\n}\n",
        [(5, NOT_WRITTEN)],
    ),
    "unsized": (
        "int f(out char *s, unsigned n)\n{\n  if (!n)\n    return 0;\n  *s = 0;\n  return 1;\n}\n",
        [(4, NOT_WRITTEN)],
    ),
    "wrong_edge": (
        "int f(out char s[n], unsigned n)\n{\n  if (n)\n    return 0;\n  s[0] = 0;\n  return 1;\n}\n",
        [(4, NOT_WRITTEN)],
    ),
}


@pytest.mark.parametrize("name", sorted(CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CLEAN[name], opt) == []


@pytest.mark.parametrize("name", sorted(BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_still_reported(tmp_path, name, opt):
    body, expected = BAD[name]
    assert _diags(tmp_path, body, opt) == expected
