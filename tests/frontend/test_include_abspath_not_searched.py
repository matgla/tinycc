"""An absolute #include / __has_include path names one file.

When opening it failed, parse_include went on to search the include directories
with the name appended ("/stdio.h" opened <sysinclude>/stdio.h).
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def preprocess(tcc, tmp_path, source, *args):
    inc = tmp_path / "inc"
    inc.mkdir(exist_ok=True)
    (inc / "present.h").write_text("int present;\n")
    src = tmp_path / "t.c"
    src.write_text(source)
    return subprocess.run([tcc, "-ccompat", "-E", f"-I{inc}", f"-isystem{inc}", *args, str(src)],
                          capture_output=True, text=True)


def test_missing_absolute_include_is_an_error(tcc, tmp_path):
    r = preprocess(tcc, tmp_path, '#include "/present.h"\n')
    assert r.returncode != 0 and "not found" in r.stderr, (r.stdout, r.stderr)


def test_missing_absolute_include_angle_is_an_error(tcc, tmp_path):
    r = preprocess(tcc, tmp_path, "#include </present.h>\n")
    assert r.returncode != 0 and "not found" in r.stderr, (r.stdout, r.stderr)


def test_has_include_of_missing_absolute_path_is_false(tcc, tmp_path):
    src = '#if __has_include("/present.h")\nyes\n#else\nno\n#endif\n'
    r = preprocess(tcc, tmp_path, src)
    assert r.returncode == 0 and "no" in r.stdout and "yes" not in r.stdout, (r.stdout, r.stderr)


def test_existing_absolute_include_and_relative_ones_work(tcc, tmp_path):
    present = tmp_path / "inc" / "present.h"
    (tmp_path / "inc").mkdir(exist_ok=True)
    present.write_text("int present;\n")
    r = preprocess(tcc, tmp_path, f'#include "{present}"\n#include "present.h"\n#include <present.h>\n')
    assert r.returncode == 0 and r.stdout.count("int present;") >= 1, (r.stdout, r.stderr)
