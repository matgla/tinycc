"""After an error inside a do body, recovery still parses `while (cond) ;`.

recover_resume closed the body's `}` and went on with statements, so the
`while (x)` tail was read as a new while statement whose body was the next
statement: a missing `;` after it was never reported.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def errors(tcc, tmp_path, source, *flags):
    src = tmp_path / "r.c"
    src.write_text(source)
    r = subprocess.run([tcc, "-ccompat", "-c", "-o", str(tmp_path / "r.o"), *flags, str(src)],
                       capture_output=True, text=True)
    return [l.split("r.c:", 1)[1] for l in r.stderr.splitlines() if "error: " in l]


def test_missing_semicolon_after_do_while_is_reported(tcc, tmp_path):
    e = errors(tcc, tmp_path, """int f(int x, int y)
{
  do {
    bad1;
  } while (x)
  y = 1;
  return y;
}
""")
    assert len(e) == 2 and "'bad1' undeclared" in e[0] and "';' expected" in e[1], e


def test_a_well_formed_do_while_adds_no_error(tcc, tmp_path):
    e = errors(tcc, tmp_path, """int f(int x, int y)
{
  do {
    bad1;
  } while (x);
  y = 1;
  return y;
}
""")
    assert len(e) == 1 and "'bad1' undeclared" in e[0], e


def test_nested_do_while_tails(tcc, tmp_path):
    e = errors(tcc, tmp_path, """int f(int x, int y)
{
  do {
    do {
      bad1;
    } while (y);
    y = 1;
  } while (x);
  return y;
}
""")
    assert len(e) == 1 and "'bad1' undeclared" in e[0], e


def test_error_in_the_do_condition_is_reported_once(tcc, tmp_path):
    e = errors(tcc, tmp_path, """int f(int x)
{
  do {
    bad1;
  } while (nope);
  return x;
}
""")
    assert len(e) == 2 and "'bad1' undeclared" in e[0] and "'nope' undeclared" in e[1], e


def test_do_without_braces_is_unchanged(tcc, tmp_path):
    e = errors(tcc, tmp_path, """int f(int x)
{
  if (x) { bad1; }
  do x--; while (x);
  return x;
}
""")
    assert len(e) == 1 and "'bad1' undeclared" in e[0], e
