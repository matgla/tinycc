"""-Wdeprecated-declarations for nested functions.

An `auto` prototype's __attribute__((deprecated)) was dropped: the prototype
path skipped attr_apply_decl_facts, and nested_auto_adopt overwrote the
symbol's attributes with the definition's, losing the facts the prototype had.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def warnings(tcc, tmp_path, source):
    src = tmp_path / "n.c"
    src.write_text(source)
    r = subprocess.run([tcc, "-ccompat", "-c", "-Wdeprecated-declarations", "-o", str(tmp_path / "n.o"), str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return [l.split("n.c:", 1)[1] for l in r.stderr.splitlines() if "warning:" in l and "deprecated" in l]


def test_auto_prototype_deprecated(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """int main(void) {
    auto int f(int x) __attribute__((deprecated));
    int (* volatile p)(int) = f;
    int f(int x) { return x + 1; }
    return p(3) + f(4);
}
""")
    assert [x.split(":")[0] for x in w] == ["3", "5"], w


def test_auto_prototype_without_attribute_is_quiet(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """int main(void) {
    auto int f(int x);
    int (* volatile p)(int) = f;
    int f(int x) { return x + 1; }
    return p(3) + f(4);
}
""")
    assert w == [], w


def test_definition_with_its_own_deprecated_attribute(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """int main(void) {
    int f(int x) __attribute__((deprecated));
    auto int g(int x) __attribute__((deprecated));
    int (* volatile p)(int) = g;
    int g(int x) { return x + 1; }
    return p(3) + g(4);
}
""")
    assert [x.split(":")[0] for x in w] == ["4", "6"], w
