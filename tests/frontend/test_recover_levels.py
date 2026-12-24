"""What recovery parses after an error keeps the context of each brace.

`break`, `continue` and `case` were judged by where the error was, not by the
block they stand in; a `for` statement's declaration outlived its body; a
skip inside an initializer's saved tokens took their end for the block's.
"""

import pytest

from test_recover_do_while_tail import errors, tcc  # noqa: F401

CONTEXT = """int g(int x)
{
  for (int i = 0; i < x; i++) {
    bad2;
  }
  return i;
}
int f(int x)
{
  while (x) {
    bad1;
  }
  break;
  continue;
  return 0;
}
int h(int x, int y)
{
  switch (x) {
  case 0:
    switch (y) {
    case 1:
      bad3;
    }
    break;
  }
  case 3:
  break;
  for (;;) { if (x) { bad4; break; } continue; }
  continue;
  do { bad5; break; } while (x);
  while (x) { switch (y) { default: { bad6; continue; } } continue; }
  default: return 0;
}
"""

INITIALIZERS = """int f(void)
{
  int a[] = { 1, 2, nosuch };
  bad2;
  return a[0];
}
int g(void) { bad3; return 0; }
int h(void)
{
  struct { int x, y; } s[] = { {1, nosuch2}, {3, 4} };
  char c[] = { bad5, 0 }, *p = bad6;
  bad7;
  { int b[] = { bad8 } ; }
  bad9;
  return s[0].x;
}
int i(void) { bad10; return 0; }
"""


def lines(found):
    return [(int(e.split(":")[0]), e.split("error: ", 1)[1]) for e in found if "error: " in e]


def test_each_level_has_its_own_context(tcc, tmp_path):
    got = lines(errors(tcc, tmp_path, CONTEXT, "-fmax-errors=30"))
    assert got == [
        (4, "'bad2' undeclared"),
        (6, "'i' undeclared"),
        (11, "'bad1' undeclared"),
        (13, "cannot break"),
        (14, "cannot continue"),
        (23, "'bad3' undeclared"),
        (27, "switch expected"),
        (29, "'bad4' undeclared"),
        (30, "cannot continue"),
        (31, "'bad5' undeclared"),
        (32, "'bad6' undeclared"),
        (33, "switch expected"),
    ], got


@pytest.mark.parametrize("level", ["-O0", "-O2"])
def test_error_in_an_initializer_of_unknown_size(tcc, tmp_path, level):
    got = lines(errors(tcc, tmp_path, INITIALIZERS, "-fmax-errors=30", level))
    assert [n for n, _ in got] == [3, 4, 7, 10, 11, 12, 13, 14, 17], got
