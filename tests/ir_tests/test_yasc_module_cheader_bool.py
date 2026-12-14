"""yasc modules: `bool` in a module's C header.

docs/yasc_modules.md "The C header".  yasc has `bool`, `true` and `false`
as words; C before C23 has them from <stdbool.h>.  A C header that uses them
includes <stdbool.h> itself, once, so it compiles alone as C11.
"""

import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _header(tmp_path, src):
    (tmp_path / "m.yc").write_text(src)
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-fmodule-dir=ifc", "-fmodule-header=hdr", "-c", "m.yc", "-o", "m.o"],
        capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    return (tmp_path / "hdr" / "m.h").read_text()


def _c11(tmp_path, text):
    (tmp_path / "use.c").write_text(text)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-std=c11", "-Ihdr", "-c", "use.c", "-o", "use.o"],
        capture_output=True, text=True, cwd=tmp_path)


def test_bool_in_an_export_includes_stdbool(tmp_path):
    h = _header(tmp_path, "module m;\nexport public {\n  bool ok(int x);\n}\nbool ok(int x) { return x > 0; }\n")
    assert h.count("#include <stdbool.h>") == 1, h
    assert "bool ok(int x)" in h, h
    proc = _c11(tmp_path, '#include <m.h>\nint f(void) { bool b = ok(1); return b == true; }\n')
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_true_in_a_static_inline_body_includes_stdbool(tmp_path):
    """a static inline function's body is in the C header, `true` and all"""
    h = _header(tmp_path, "module m;\nexport public {\n  static inline int yes(void) { return true; }\n}\n")
    assert h.count("#include <stdbool.h>") == 1, h
    proc = _c11(tmp_path, "#include <m.h>\nint f(void) { return yes(); }\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_stdbool_included_by_the_module_once(tmp_path):
    h = _header(tmp_path, "module m;\n#include <stdbool.h>\nexport public {\n  bool ok(int x);\n}\n"
                          "bool ok(int x) { return x > 0; }\n")
    assert h.count("stdbool.h") == 1, h


def test_no_bool_no_stdbool(tmp_path):
    """only a header that uses the words includes it: `boolean` is no `bool`"""
    h = _header(tmp_path, "module m;\nexport public {\n  int boolean(int falsey);\n}\n"
                          "int boolean(int falsey) { return !falsey; }\n")
    assert "stdbool.h" not in h, h
