"""A "duplicate member" error leaves no mark behind.

check_fields marks each member name while it walks the struct; the error was
raised in the middle of the walk, the walk that clears the marks then toggled
the duplicated name once too often, and the next struct with a member of that
name was rejected too (and everything using it).
"""

import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """\
struct A { int a; int b; int a; };
struct B { int a; int b; };
struct C { int x; struct { int b; int a; }; int a; };
struct D { int a; int b; };
int f(struct B *p, struct D *q) { return p->a + p->b + q->a; }
int main(void) { struct B x = {1, 2}; struct D y = {3, 4}; return f(&x, &y); }
"""


def test_duplicate_member_does_not_poison_later_structs(request, tmp_path):
    tcc = str(_find_compiler(request.config.getoption("--compiler")).resolve())
    src = tmp_path / "t.c"
    src.write_text(SOURCE)
    r = subprocess.run([tcc, "-ccompat", "-c", str(src), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    assert r.returncode != 0
    errors = [l for l in r.stderr.splitlines() if "error" in l]
    assert errors[0].startswith(f"{src}:1:") and "duplicate member 'a'" in errors[0], r.stderr
    assert errors[1].startswith(f"{src}:3:") and "duplicate member 'a'" in errors[1], r.stderr
    assert len(errors) == 2, r.stderr
