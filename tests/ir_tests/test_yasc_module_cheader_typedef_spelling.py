"""yasc modules: a typedef of a compiler's type macro keeps the macro.

docs/yasc_modules.md "The C header".  `typedef __SIZE_TYPE__ size_t;` is
size_t on every target only as written: `unsigned int` on ARM is wrong on
x86_64.  The C header keeps a predefined `__X__` macro's name; any other
type is written as the module's compile reads it.
"""

import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _header(tmp_path, exports, before=""):
    (tmp_path / "m.yc").write_text(f"module m;\n{before}export public {{\n{exports}}}\n")
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-fmodule-dir=ifc", "-fmodule-header=hdr", "-c", "m.yc", "-o", "m.o"],
        capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    text = (tmp_path / "hdr" / "m.h").read_text()
    return text[text.index("#else"):]


def test_predefined_type_macros_keep_their_names(tmp_path):
    c = _header(tmp_path, "  typedef __SIZE_TYPE__ size_t;\n  typedef __WCHAR_TYPE__ wchar_t;\n"
                          "  typedef __PTRDIFF_TYPE__ ptrdiff_t;\n")
    assert "typedef __SIZE_TYPE__ size_t;" in c, c
    assert "typedef __WCHAR_TYPE__ wchar_t;" in c, c
    assert "typedef __PTRDIFF_TYPE__ ptrdiff_t;" in c, c


def test_other_types_are_written_as_read(tmp_path):
    """a plain type, an array of a macro type, and a macro the header could
    not see (defined by the module's own source) are the types they are"""
    c = _header(tmp_path, "  typedef unsigned long ul_t;\n  typedef __SIZE_TYPE__ sizes_t[4];\n"
                          "  typedef MYTYPE my_t;\n", before="#define MYTYPE long\n")
    assert "typedef unsigned long ul_t;" in c, c
    assert "__SIZE_TYPE__" not in c and "sizes_t[4]" in c, c
    assert "MYTYPE" not in c and "typedef long my_t;" in c, c


def test_the_header_reads_as_c(tmp_path):
    _header(tmp_path, "  typedef __SIZE_TYPE__ size_t;\n  size_t count(void);\n")
    (tmp_path / "use.c").write_text("#include <m.h>\nsize_t f(void) { return count() + sizeof(size_t); }\n")
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", "-Ihdr", "-c", "use.c", "-o", "use.o"],
                          capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
