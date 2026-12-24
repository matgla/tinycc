"""The compiler's own runtime (libtcc1) builds with no system header: a cross
build on a machine whose C library headers this compiler cannot read (CI's
multiarch Ubuntu) stopped in lib/bitint.c on <stdint.h>."""

import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
SOURCES = [ROOT / "lib" / f"{n}.c" for n in ("libtcc1", "builtin", "armeabi", "bitint", "ssp", "ubsan", "yasc", "fortify_printf")]
SOURCES += sorted(p for p in (ROOT / "lib" / "fp" / "soft").glob("*.c") if not p.name.startswith("test_"))


@pytest.mark.parametrize("source", SOURCES, ids=lambda p: p.stem)
def test_runtime_source_needs_no_system_header(tmp_path, source):
    cmd = [str(ROOT / "armv8m-tcc"), "-ccompat", "-nostdinc", f"-I{ROOT}/include", f"-I{ROOT}/lib/fp", f"-I{ROOT}/lib/fp/soft"]
    result = subprocess.run([*cmd, "-c", str(source), "-o", str(tmp_path / "x.o")], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
