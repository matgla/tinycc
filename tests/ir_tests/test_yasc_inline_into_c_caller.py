"""yasc: a yasc body inlined into a caller written in C (a static function
whose prototype and caller are in a C header, as utest.h's UTEST() writes
them) is checked as in its own compile: a plain local still takes a read-only
value, at every -O level, and a write through it is still an error.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

HEADER = """void (*slot)(void);
static void run(void);
static void wrap(void) { run(); }
static void __attribute__((constructor)) reg(void) { slot = &wrap; }
"""

LEVELS = ["-O0", "-O1", "-O2", "-Os"]


def _compile(tmp_path, body, level):
    (tmp_path / "h.h").write_text(HEADER)
    src = tmp_path / "t.yc"
    src.write_text('#include "h.h"\nchar *?view get(char *s);\n' + body)
    return subprocess.run(
        [str(TCC), level, "-Wall", "-c", str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True, text=True, cwd=tmp_path,
    )


@pytest.mark.parametrize("level", LEVELS)
def test_plain_local_takes_a_read_only_value(tmp_path, level):
    proc = _compile(tmp_path, """void run(void) {
  char *?p = get("r");
  @discard(p);
}
""", level)
    assert proc.returncode == 0, proc.stderr
    assert "discards" not in proc.stderr


@pytest.mark.parametrize("level", LEVELS)
def test_write_through_it_is_still_an_error(tmp_path, level):
    proc = _compile(tmp_path, """void run(void) {
  char *?p = get("r");
  if (p)
    *p = 'x';
}
""", level)
    assert proc.returncode != 0
    assert "t.yc:6: error: writing through 'p'" in proc.stderr, proc.stderr
    assert "discards" not in proc.stderr
