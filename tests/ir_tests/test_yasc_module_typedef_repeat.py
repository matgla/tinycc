"""yasc modules: a unit may repeat a typedef of a struct that a module's header
brought (C11 6.7p3), the tag included.  The module's tag is M.x inside the
compiler, so the redefinition check took it for another struct's.
"""

import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

TCC = Path(__file__).parent.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

MODULE = "module m;\nexport public {\n  typedef struct ctx { int pid; int sig; } ctx;\n  int use(ctx *c);\n}\n" \
         "int use(ctx *c) { return c->pid + c->sig; }\n"


def _build(tmp_path, repeated):
    (tmp_path / "m.yc").write_text(MODULE)
    subprocess.run([str(TCC), *INCLUDE_FLAGS, "-fmodule-dir=ifc", "-fmodule-header=hdr", "-c", "m.yc", "-o", "m.o"],
                   check=True, cwd=tmp_path)
    (tmp_path / "t.yc").write_text(f"#include \"hdr/m.h\"\n{repeated}\n"
                                   "int f(void) { ctx c = {.pid = 1, .sig = 2}; return use(&c); }\n")
    return subprocess.run([str(TCC), *INCLUDE_FLAGS, "-I.", "-fmodule-dir=ifc", "-c", "t.yc", "-o", "t.o"],
                          capture_output=True, text=True, cwd=tmp_path)


def test_the_same_struct_is_accepted(tmp_path):
    proc = _build(tmp_path, "typedef struct ctx { int pid; int sig; } ctx;")
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("other", ["typedef struct other { int pid; int sig; } ctx;",
                                   "typedef struct ctx { int pid; int number; } ctx;"], ids=["tag", "member"])
def test_another_struct_is_refused(tmp_path, other):
    proc = _build(tmp_path, other)
    assert proc.returncode != 0 and "incompatible redefinition of 'ctx'" in proc.stderr, proc.stderr
