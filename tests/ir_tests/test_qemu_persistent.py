"""A reused QEMU (qemu_persistent.py) runs a guest as a fresh one does.

Each program runs twice on the same reused machine and once on a fresh QEMU;
output and exit status must agree.  The programs cover what the reuse has to
reproduce: the exit status through _exit, a fault that leaves through SYS_EXIT
(QEMU exits; the next run starts another), argc from the semihosting command
line, the stack and heap newlib's crt0 places from SYS_HEAPINFO (printf of a
float allocates), and RAM that reads as zero although the run before wrote it.
"""
import os
import subprocess
import tempfile
import time

import pytest

from qemu_run import (IS_X86_64, CompileConfig, _normalize_newlines, build_qemu_command,
                      compile_testcase)

pytestmark = pytest.mark.skipif(IS_X86_64, reason="QEMU only")

MACHINE = "mps2-an505"

PROGRAMS = {
    "status": '#include <stdio.h>\nint main(void){ printf("seven\\n"); return 7; }\n',
    "fault": '#include <stdio.h>\nint main(void){ volatile int *p = (int *)0xF0000000;'
             ' printf("before\\n"); return *p; }\n',
    "argc": '#include <stdio.h>\nint main(int argc, char **argv){ (void)argv;'
            ' printf("argc %d %g\\n", argc, 1.5 * argc); return 0; }\n',
    # Writes far into RAM, then checks it reads as zero on the next run.
    "dirty": '#include <stdio.h>\n#include <stdlib.h>\n'
             'int main(void){ unsigned char *p = malloc(1 << 20); unsigned s = 0;'
             ' for (int i = 0; i < (1 << 20); i++) s += p[i];'
             ' for (int i = 0; i < (1 << 20); i++) p[i] = 0xA5;'
             ' printf("sum %u\\n", s); return 0; }\n',
}


def _elf(tmp_path, name):
    src = tmp_path / f"{name}.c"
    src.write_text(PROGRAMS[name])
    r = compile_testcase([src], MACHINE, config=CompileConfig(extra_cflags="-O1", output_dir=tmp_path / name))
    assert r.success, "\n".join(r.output_lines[-10:])
    return r.elf_file


def _fresh(elf):
    p = subprocess.run(build_qemu_command(MACHINE, elf).split(), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=30)
    return _normalize_newlines(p.stdout), p.returncode


def _reused(elf):
    import qemu_persistent
    sut = qemu_persistent.POOL.acquire(MACHINE, elf)
    assert sut is not None, "the image did not qualify for a reused QEMU"
    sut.wait(timeout=30)
    out = sut.read_remaining()
    sut.close()
    return out, sut.exitstatus


@pytest.mark.parametrize("name", sorted(PROGRAMS))
def test_reused_qemu_matches_a_fresh_one(tmp_path, name, monkeypatch):
    monkeypatch.delenv("TCC_IRTEST_PERSISTENT_QEMU", raising=False)
    elf = _elf(tmp_path, name)
    fresh = _fresh(elf)
    assert _reused(elf) == fresh
    assert _reused(elf) == fresh  # the same machine again, after a run that wrote RAM


def test_expected_results(tmp_path):
    assert _fresh(_elf(tmp_path, "status"))[1] == 7
    out, rc = _fresh(_elf(tmp_path, "fault"))
    assert rc != 0 and "HardFault" in out
    assert _fresh(_elf(tmp_path, "argc"))[0] == "argc 1 1.5\n"
    assert _fresh(_elf(tmp_path, "dirty"))[0] == "sum 0\n"


def _record_ram_files(monkeypatch):
    """The /dev/shm RAM files the machines of this test create."""
    created = []
    real = tempfile.mkstemp

    def mkstemp(*a, **k):
        fd, path = real(*a, **k)
        if os.path.basename(path).startswith("tcc_qemu_ram_"):
            created.append(path)
        return fd, path
    monkeypatch.setattr(tempfile, "mkstemp", mkstemp)
    return created


def test_long_tmpdir_still_reuses_qemu(tmp_path, monkeypatch):
    """The gdbstub socket fits an AF_UNIX path whatever TMPDIR is.

    sun_path holds 107 bytes; with the socket in the scratch directory under a
    long TMPDIR, QEMU could not create it and exited, and every run waited 2 x
    10 s for a gdbstub that never came, leaking a 16 MB RAM file each time.
    """
    import qemu_persistent
    monkeypatch.delenv("TCC_IRTEST_PERSISTENT_QEMU", raising=False)
    elf = _elf(tmp_path, "status")
    fresh = _fresh(elf)
    deep = tmp_path / "t"
    while len(str(deep)) < 120:
        deep = deep / ("long_tmpdir_" + "x" * 20)
    deep.mkdir(parents=True)
    monkeypatch.setenv("TMPDIR", str(deep))
    monkeypatch.setattr(tempfile, "tempdir", None)
    created = _record_ram_files(monkeypatch)
    pool = qemu_persistent.Pool()
    start = time.monotonic()
    try:
        assert str(pool._scratch_dir()).startswith(str(deep))  # scratch files stay under TMPDIR
        sut = pool.acquire(MACHINE, elf)
        assert sut is not None, "no reused QEMU under a long TMPDIR"
        sut.wait(timeout=30)
        out = sut.read_remaining()
        sut.close()
        assert (out, sut.exitstatus) == fresh
    finally:
        pool.shutdown()
    assert time.monotonic() - start < 15
    assert created and not [p for p in created if os.path.exists(p)], "RAM file leaked"


def test_qemu_dying_at_start_falls_back_once(tmp_path, monkeypatch):
    """A QEMU that exits at start: one attempt, a warning with its output and
    status, then fresh QEMUs (acquire -> None) without starting it again."""
    import qemu_persistent
    monkeypatch.delenv("TCC_IRTEST_PERSISTENT_QEMU", raising=False)
    elf = _elf(tmp_path, "status")
    bindir = tmp_path / "bin"
    bindir.mkdir()
    starts = tmp_path / "starts"
    fake = bindir / "qemu-system-arm"
    fake.write_text(f"#!/bin/sh\necho x >> {starts}\necho 'qemu: fake start failure' >&2\nexit 3\n")
    fake.chmod(0o755)
    monkeypatch.setenv("PATH", f"{bindir}{os.pathsep}{os.environ['PATH']}")
    created = _record_ram_files(monkeypatch)
    pool = qemu_persistent.Pool()
    start = time.monotonic()
    try:
        with pytest.warns(RuntimeWarning, match=r"(?s)fake start failure.*status 3|status 3.*fake start failure"):
            assert pool.acquire(MACHINE, elf) is None
        assert pool.acquire(MACHINE, elf) is None
    finally:
        pool.shutdown()
    assert time.monotonic() - start < 5
    assert starts.read_text().count("x") == 1
    assert created and not [p for p in created if os.path.exists(p)], "RAM file leaked"
