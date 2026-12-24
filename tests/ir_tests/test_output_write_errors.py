"""Write errors on tcc's output file (obj/tccelf_output.c tcc_write_elf_file).

A write that does not reach the file (full disk, file size limit, I/O error)
is an error: tcc reports it, exits non-zero and removes the partial file.
RLIMIT_FSIZE with SIGXFSZ ignored stands in for a full disk.
"""

import resource
import signal
import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

BIG = "char x[8192] = {1};\nint f(void);\nint _start(void);\nint f(void) { return 1; }\nint _start(void) { return f(); }\n"


def _limit(nbytes):
    def apply():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (nbytes, nbytes))

    return apply


def _run(tmp_path, *flags, out="big.o", limit=None):
    src = tmp_path / "big.c"
    src.write_text(BIG)
    # -B, -L: a link finds libtcc1 and the FP library in the build tree
    top = TCC.parent
    cmd = [str(TCC), f"-B{top}", f"-L{top}/lib", *flags, str(src), "-o", str(tmp_path / out)]
    return subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        cwd=tmp_path,
        timeout=30,
        restore_signals=False,
        preexec_fn=_limit(limit) if limit is not None else None,
    )


def test_object_written_whole_without_a_limit(tmp_path):
    proc = _run(tmp_path, "-c")
    assert proc.returncode == 0, proc.stderr
    assert (tmp_path / "big.o").stat().st_size > 8192


def test_object_written_under_a_roomy_limit(tmp_path):
    proc = _run(tmp_path, "-c", limit=1 << 20)
    assert proc.returncode == 0, proc.stderr
    assert (tmp_path / "big.o").stat().st_size > 8192


def test_truncated_object_is_an_error(tmp_path):
    proc = _run(tmp_path, "-c", limit=2048)
    assert proc.returncode != 0, "truncated object reported success"
    assert "big.o" in proc.stderr
    assert not (tmp_path / "big.o").exists(), "partial object left behind"


def test_truncated_executable_is_an_error(tmp_path):
    full = _run(tmp_path, "-nostdlib", out="big")
    assert full.returncode == 0, full.stderr
    (tmp_path / "big").unlink()
    proc = _run(tmp_path, "-nostdlib", out="big", limit=2048)
    assert proc.returncode != 0, "truncated executable reported success"
    assert "big" in proc.stderr
    assert not (tmp_path / "big").exists(), "partial executable left behind"
