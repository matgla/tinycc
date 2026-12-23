"""yasc modules: a unit that gets a module's c_header text from an import and
from the module's own C header must read it once."""

import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

TCC = Path(__file__).parent.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, name, text):
    (tmp_path / name).write_text(text)
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-fmodule-dir=ifc", "-fmodule-header=hdr", "-Ihdr", "-c", name, "-o", name + ".o"],
        capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0 and "error:" not in proc.stderr, proc.stderr


def _module(name, body):
    return f"#pragma yasc\nmodule {name};\n{body}"


BLOCK = "#pragma yasc c_header begin\nstatic inline int f_fn(void) { return 9; }\n#pragma yasc c_header end\n"


def test_header_included_after_the_import(tmp_path):
    _cc(tmp_path, "f.yc", _module("f", BLOCK + "export public { constexpr int fk = 1; }\n"))
    _cc(tmp_path, "g.yc", _module("g", "export public { import f; constexpr int gk = 1; }\n"))
    _cc(tmp_path, "u.c", "#pragma yasc\nimport f;\n#include <f.h>\nint u(void) { return f_fn() + fk; }\n")
    _cc(tmp_path, "v.c", "#pragma yasc\nimport g;\n#include <f.h>\nint u(void) { return f_fn() + gk; }\n")


def test_import_of_a_module_that_includes_another_ones_header(tmp_path):
    _cc(tmp_path, "x.yc", _module("x", "export public\n{\n" + BLOCK + "  constexpr int xk = 1;\n}\n"))
    _cc(tmp_path, "z.yc", _module("z", 'export public\n{\n#include "x.h"\n  constexpr int zk = 3;\n}\n'))
    _cc(tmp_path, "a.yc", _module("a", "import z;\nint u(void) { return zk + f_fn(); }\n"))
    _cc(tmp_path, "b.yc", _module("b", '#include "x.h"\nint u2(void) { return f_fn(); }\n'))


def test_plain_c_still_gets_the_blocks_from_the_header(tmp_path):
    _cc(tmp_path, "f.yc", _module("f", BLOCK + "export public { constexpr int fk = 1; }\n"))
    _cc(tmp_path, "w.c", "#include <f.h>\nint u(void) { return f_fn() + fk; }\n")


def test_constants_of_a_module_first_loaded_through_another_ones_header(tmp_path):
    """m's export section includes c.h, so m's importer loads c quietly and then
    opens c.h: the text is not read again, the names c exports still are."""
    _cc(tmp_path, "c.yc", _module("c", "export public { constexpr int CMAX = 32; }\n"))
    _cc(tmp_path, "m.yc", _module("m", "export public\n{\n#include <c.h>\n  typedef int mt;\n}\n"))
    _cc(tmp_path, "a.yc", _module("a", "export public { import m: mt; }\nimport c: CMAX;\nint f(void) { return CMAX; }\n"))
    _cc(tmp_path, "b.yc", _module("b", "export public { import m: mt; }\nimport c;\nint g(void) { return c.CMAX; }\n"))
