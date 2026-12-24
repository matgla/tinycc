"""C23's keywords as names: identifiers before C23 (`constexpr` was a keyword at
every -std=, which refused zig's generated C), refused as a declared name in
C23.  tcc keeps `constexpr int X` before C23 as an extension.
`int b, thread_local;` in a struct crashed the compiler.
"""

import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).parents[2] / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

C23_WORDS = ["alignas", "alignof", "bool", "constexpr", "false", "nullptr", "static_assert", "thread_local", "true"]


def _compile(tmp_path, std, source):
    (tmp_path / "t.c").write_text(source)
    return subprocess.run([str(TCC), f"-std={std}", "-c", "t.c", "-o", "t.o"], capture_output=True, text=True, cwd=tmp_path)


@pytest.mark.parametrize("word", C23_WORDS)
@pytest.mark.parametrize("std", ["c99", "gnu11", "gnu17"])
def test_a_c23_word_is_a_name_before_c23(tmp_path, std, word):
    proc = _compile(tmp_path, std,
                    f"struct s {{ int {word}, b; }};\nstatic int f(struct s *p)\n{{\n"
                    f"  struct s r = {{.{word} = 1}};\n  int {word} = p->{word};\n  return {word} + r.{word};\n}}\n"
                    "int g(void);\nint g(void) { struct s v = {2, 3}; return f(&v); }\n")
    assert proc.returncode == 0, proc.stderr


def test_constexpr_names_a_type_before_c23(tmp_path):
    proc = _compile(tmp_path, "gnu11", "typedef int constexpr;\nextern constexpr x;\nstruct s { constexpr constexpr; };\n")
    assert proc.returncode == 0, proc.stderr


@pytest.mark.parametrize("word", ["alignas", "constexpr", "thread_local", "int", "while"])
@pytest.mark.parametrize("decl", ["struct s {{ int b, {0}; }};", "int b, {0};", "int ({0});"], ids=["member", "object", "nested"])
def test_a_keyword_is_no_name(tmp_path, decl, word):
    proc = _compile(tmp_path, "gnu23", decl.format(word) + "\n")
    assert proc.returncode == 1 and "error: " in proc.stderr, (proc.returncode, proc.stderr)


def test_a_keyword_is_no_parameter_name(tmp_path):
    proc = _compile(tmp_path, "gnu23", "void f(int a, int if);\n")
    assert proc.returncode == 1 and "identifier expected" in proc.stderr, proc.stderr
