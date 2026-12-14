"""A .yc file (or -x yc) is yasc whatever the command line says.

A build hands every file the same flags -- build_rootfs.sh gives libc's
compiles -ccompat -- so the extension is what tells the yasc sources apart:
a .yc file is compiled as if -ccompat were not there (the safe defaults, the
yasc dialect from its first line), and the options come back for the files
after it.  docs/yasc_modules.md, "File names".
"""

import shutil
import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

# regular C that yasc refuses: a plain pointer result
PLAIN = "int *pick(int *p);\nint *pick(int *p) { return p; }\n"
PLAIN_ERROR = "plain pointer in yasc"


def _tcc(cwd, *args, stdin=None):
    return subprocess.run([str(TCC), *INCLUDE_FLAGS, *args], cwd=cwd, input=stdin, capture_output=True, text=True)


def test_yc_is_yasc_under_ccompat(tmp_path):
    (tmp_path / "a.yc").write_text(PLAIN)
    (tmp_path / "a.c").write_text(PLAIN)
    proc = _tcc(tmp_path, "-ccompat", "-c", "a.yc")
    assert proc.returncode != 0 and PLAIN_ERROR in proc.stderr, proc.stderr
    proc = _tcc(tmp_path, "-ccompat", "-c", "a.c")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_yc_is_yasc_under_a_c_standard(tmp_path):
    (tmp_path / "a.yc").write_text(PLAIN)
    proc = _tcc(tmp_path, "-std=gnu99", "-c", "a.yc")
    assert proc.returncode != 0 and PLAIN_ERROR in proc.stderr, proc.stderr


def test_options_come_back_after_a_yc_file(tmp_path):
    # the .c after the .yc is regular C again, the -ccompat of the command line
    (tmp_path / "a.yc").write_text("int one(void);\nint one(void) { return 1; }\n")
    (tmp_path / "b.c").write_text(PLAIN)
    proc = _tcc(tmp_path, "-ccompat", "-fsyntax-only", "a.yc", "b.c")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    # and the .c before it does not make the .yc regular C
    proc = _tcc(tmp_path, "-ccompat", "-fsyntax-only", "b.c", "a.yc")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    (tmp_path / "c.yc").write_text(PLAIN)
    proc = _tcc(tmp_path, "-ccompat", "-fsyntax-only", "b.c", "c.yc", "b.c")
    assert proc.returncode != 0 and proc.stderr.count(PLAIN_ERROR) >= 1, proc.stderr
    assert "b.c" not in proc.stderr, proc.stderr


def test_x_yc_on_stdin(tmp_path):
    # an editor checks the unsaved buffer on stdin: -x yc says what it is
    proc = _tcc(tmp_path, "-ccompat", "-fsyntax-only", "-x", "yc", "-", stdin=PLAIN)
    assert proc.returncode != 0 and PLAIN_ERROR in proc.stderr, proc.stderr
    # -x c after it goes back to the extension's / the command line's choice
    proc = _tcc(tmp_path, "-ccompat", "-fsyntax-only", "-x", "yc", "-x", "c", "-", stdin=PLAIN)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_yc_object_name_and_modules(tmp_path):
    (tmp_path / "geom.yc").write_text("module geom export {\n  int twice(int x);\n}\n\nint twice(int x) { return 2 * x; }\n")
    (tmp_path / "main.yc").write_text("import geom;\nint four(void);\nint four(void) { return geom.twice(2); }\n")
    proc = _tcc(tmp_path, "-ccompat", "-c", "geom.yc")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert (tmp_path / "geom.o").exists() and (tmp_path / "geom.ymi").exists()
    proc = _tcc(tmp_path, "-ccompat", "-c", "main.yc")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    proc = _tcc(tmp_path, "-ccompat", "-fmodule-deps", "geom.yc", "main.yc")
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.split("\n")[:4] == ["file geom.yc", "module geom", "file main.yc", "import geom"], proc.stdout


@pytest.mark.skipif(not shutil.which("arm-none-eabi-nm"), reason="needs arm-none-eabi-nm")
def test_yc_and_c_objects_are_the_same(tmp_path):
    # the extension changes the checks, not the code
    body = "int add(int a, int b);\nint add(int a, int b) { return a + b; }\n"
    (tmp_path / "a.yc").write_text(body)
    (tmp_path / "b.c").write_text("#pragma yasc\n" + body)
    assert _tcc(tmp_path, "-O1", "-c", "a.yc").returncode == 0
    assert _tcc(tmp_path, "-O1", "-c", "b.c").returncode == 0
    dis = [
        subprocess.run(["arm-none-eabi-objdump", "-d", str(tmp_path / o)], capture_output=True, text=True).stdout
        for o in ("a.o", "b.o")
    ]
    strip = lambda d: [line for line in d.splitlines() if "\t" in line]
    assert strip(dis[0]) == strip(dis[1])
