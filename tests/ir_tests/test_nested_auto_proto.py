"""A block-scope `auto` prototype declares a GNU nested function defined later
in the same block (bug_nested_fn_auto_proto_early_call.c runs the uses before
the definition).  Without that definition, or with a definition of another
type, the prototype is an error, as in gcc."""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _compile(tmp_path, body, opt="-O1"):
    src = tmp_path / "t.c"
    src.write_text(body)
    cmd = [str(TCC), opt, "-c", str(src), "-o", str(tmp_path / "t.o")]
    return subprocess.run(cmd, capture_output=True, text=True)


@pytest.mark.parametrize("opt", ["-O0", "-O1"])
def test_never_defined(tmp_path, opt):
    p = _compile(tmp_path, "int f(int x)\n{\n  auto int g(int);\n  return g(x);\n}\n", opt)
    assert p.returncode != 0
    assert "nested function 'g' declared but never defined" in p.stderr


def test_defined_in_another_block(tmp_path):
    p = _compile(tmp_path, "int f(void)\n{\n  auto int g(int);\n  { int g(int v) { return v; } }\n  return 0;\n}\n")
    assert p.returncode != 0
    assert "nested function 'g' declared but never defined" in p.stderr


def test_conflicting_definition(tmp_path):
    p = _compile(tmp_path, "int f(int x)\n{\n  auto int g(int);\n  int g(long v) { return v; }\n  return g(x);\n}\n")
    assert p.returncode != 0
    assert "conflicting types for 'g'" in p.stderr


def test_repeated_prototype(tmp_path):
    p = _compile(
        tmp_path,
        "int f(int x)\n{\n  auto int g(int);\n  auto int g(int);\n  int g(int v) { return v + x; }\n  return g(1);\n}\n",
    )
    assert p.returncode == 0, p.stderr
