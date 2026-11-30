"""yasc modules: a constexpr pointer to a typedef'd anonymous type.

docs/yasc_modules.md "The C header".  `constexpr sem_t *?SEM_FAILED =
nullptr;` casts to sem_t *, and an anonymous struct / union / enum has no
other name C could read: the macro names the typedef.
"""

import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _run(tmp_path, *args):
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, *args], capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


@pytest.mark.parametrize("kind,body", [("struct", "{ int v; }"), ("union", "{ int v; }"), ("enum", "{ K }")])
def test_pointer_constant_names_the_typedef(tmp_path, kind, body):
    (tmp_path / "m.yc").write_text(
        f"module m;\nexport public {{\n  typedef {kind} {body} anon_t;\n"
        "  constexpr anon_t *?NONE = nullptr;\n}\n")
    _run(tmp_path, "-fmodule-dir=ifc", "-fmodule-header=hdr", "-c", "m.yc", "-o", "m.o")
    text = (tmp_path / "hdr" / "m.h").read_text()
    assert "#define NONE ((anon_t *)0)" in text, text
    (tmp_path / "use.c").write_text("#include <m.h>\nanon_t *f(void) { return NONE; }\n")
    _run(tmp_path, "-ccompat", "-Wno-missing-prototypes", "-Werror", "-Ihdr", "-c", "use.c", "-o", "use.o")
