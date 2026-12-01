"""PLT slots go after the slots the code reads through r9.

Under -msb-relative-got (the default with text/data separation) a global's
address is one `ldr.w Rt, [r9, #imm12]`, so its GOT slot has to sit in the
first 4096 bytes.  A PLT stub reads its slot's offset from a literal of its own
and reaches any slot.  build_got_entries created the PLT slots first (glibc's
ld.so wants R_JMP_SLOT ahead of R_GLOB_DAT; the YAFF loader does not care),
so every import pushed the globals up: the native tcc, ~440 globals behind
~90 imports, failed to link with "GOT slot for ... exceeds the 4096-byte
SB-relative range" although its globals alone fit.

Only a YasOS cross builds YAFF; another cross skips this.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC_TOP = CURRENT_DIR.parent.parent
TCC = TCC_TOP / "armv8m-tcc"

IMPORTS = 120  # 120 PLT slots: 960 bytes
GLOBALS = 450  # 450 slots: 3600 bytes, + 6 reserved: under 4096 on their own


def _yasos_cross():
    if not TCC.exists():
        return False
    proc = subprocess.run([str(TCC), "-dM", "-E", "-"], input="", capture_output=True, text=True)
    return "__YasOS__" in proc.stdout


pytestmark = pytest.mark.skipif(not _yasos_cross(), reason="needs a YasOS armv8m-tcc (TARGETOS_YasOS)")


def _tcc(*args):
    return subprocess.run(
        [
            str(TCC),
            "-ccompat",
            f"-B{TCC_TOP}",
            f"-L{TCC_TOP}/lib",
            "-nostdlib",
            "-mfloat-abi=soft",
            "-Wl,-section-alignment=0x4",
            "-Wl,-oformat=yaff",
            *args,
        ],
        capture_output=True,
        text=True,
    )


def test_globals_keep_the_sbrel_range_with_many_imports(tmp_path):
    lib = tmp_path / "imp.c"
    lib.write_text("".join(f"int f{i}(int x) {{ return x + {i}; }}\n" for i in range(IMPORTS)))
    proc = _tcc("-shared", "-fPIC", "-o", str(tmp_path / "libimp.so"), str(lib))
    assert proc.returncode == 0, proc.stderr

    user = tmp_path / "user.c"
    decls = "".join(f"int f{i}(int x);\n" for i in range(IMPORTS))
    globs = "".join(f"int g{i};\n" for i in range(GLOBALS))
    calls = "".join(f"  s += f{i}(s);\n" for i in range(IMPORTS))
    reads = "".join(f"  s += g{i};\n" for i in range(GLOBALS))
    user.write_text(f"{decls}{globs}int run(int s)\n{{\n{calls}{reads}  return s;\n}}\n")
    # The library's directory in -L at compile time too: the calls are imports
    # (-fmodule-local-calls), so they go through the PLT.
    proc = _tcc(
        "-shared", "-fPIC", f"-L{tmp_path}", "-o", str(tmp_path / "libuser.so"), str(user), "-limp"
    )
    assert proc.returncode == 0, proc.stderr
    assert "exceeds the 4096-byte" not in proc.stderr
