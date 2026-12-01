"""A strong symbol defined by two linked inputs fails the link.

tcc printed "error: 'f' defined twice" while it loaded the second object or
archive member, then exited 0 and wrote the image: the output pass resets the
error count the load had raised.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SOURCES = {
    "a": "void f(void) {}\n",
    # g pulls the member in; its f clashes with a.o's
    "b": "void f(void) {}\nvoid g(void) {}\n",
    "m": "void f(void);\nvoid g(void);\nvoid _start(void) {\n  f();\n  g();\n}\n",
}
LINK = ["-nostdlib", "-static", "-Wl,-oformat=elf32-littlearm"]


def _tcc(cwd, *args):
    return subprocess.run([str(TCC), *args], cwd=cwd, capture_output=True, text=True)


@pytest.fixture
def objects(tmp_path):
    for name, text in SOURCES.items():
        (tmp_path / f"{name}.c").write_text(text)
        assert _tcc(tmp_path, "-c", f"{name}.c", "-o", f"{name}.o").returncode == 0
    assert _tcc(tmp_path, "-ar", "rcs", "libb.a", "b.o").returncode == 0
    return tmp_path


@pytest.mark.parametrize(
    "inputs",
    [
        ["m.o", "a.o", "b.o"],
        ["m.o", "a.o", "libb.a"],
        ["m.o", "a.o", "libb.a", "-Wl,--gc-sections"],
        ["m.o", "a.o", "-Wl,--start-group", "libb.a", "-Wl,--end-group"],
        # a source compiled after the clash must not forget it
        ["a.o", "b.o", "m.c"],
    ],
    ids=["objects", "archive", "gc-sections", "group", "then-a-source"],
)
def test_defined_twice_fails_the_link(objects, inputs):
    proc = _tcc(objects, *LINK, *inputs, "-o", "out.elf")
    assert "'f' defined twice" in proc.stderr
    assert proc.returncode != 0
    assert not (objects / "out.elf").exists()
