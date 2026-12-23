"""Correct yasc programs the checks refused."""

import subprocess

import pytest

from conftest import _find_compiler

PROGRAMS = {
    "pointer_difference": """\
// diag: -Wlifetime
#pragma yasc
int g_len;
void f(char *s, char *e);
void f(char *s, char *e)
{
  g_len = cast<as(int)>(e - s);
}
int main(void)
{
  return 0;
}
""",
    "returned_owned_handle": """\
// diag: -Wlifetime
#pragma yasc
int ?owned(close) open(char *p, int flags);
@discard int close(int drop owned(close) fd);
void *?owned mk(void);
int view g_fd;
const void *?g_p;
void *?owned ptr(void);
void *?owned ptr(void)
{
  void *?owned a = mk();
  g_p = a;
  return a;
}
int ?owned(close) f(void);
int ?owned(close) f(void)
{
  int ?owned(close) fd = open("a", 0);
  g_fd = fd;
  return fd;
}
int main(void)
{
  return 0;
}
""",
    "w1c_local_pointer": """\
#pragma yasc
// diag: -Wno-missing-prototypes
typedef unsigned uint32_t;
typedef union { uint32_t raw; struct { uint32_t en:1, irq:1 w1c, _r:6, div:8, _r2:16; } b; } ctrl_t;
static void f(inout volatile ctrl_t *r)
{
  ctrl_t v = *r;
  ctrl_t *p = &v;
  p->b.irq = 0;
  v.b.en = 1;
  *r = v;
}
int main(void) { return 0; }
""",
    "borrow_ternary": """\
#pragma yasc
// diag: -Wlifetime
struct cache { char *owned buf; int n; char *borrows(buf) key; char name[8];
               const char *borrows(name, static) label; };
void f2(inout struct cache *c, int x);
void f2(inout struct cache *c, int x)
{
  c->key = x ? c->buf : c->buf + 1;
}
void f4(inout struct cache *c, int x);
void f4(inout struct cache *c, int x)
{
  char *view k = x ? c->buf : c->buf + 1;
  c->key = k;
}
""",
}


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("name", PROGRAMS)
def test_accepted(tcc, tmp_path, name, opt):
    (tmp_path / "t.c").write_text(PROGRAMS[name])
    r = subprocess.run([tcc, opt, "-c", "t.c", "-o", "t.o"], capture_output=True, text=True, cwd=tmp_path)
    assert r.returncode == 0 and "error:" not in r.stderr, r.stderr


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("write", ["p->b.en = 0;", "(void)p;"])
def test_w1c_written_back_is_still_refused(tcc, tmp_path, write, opt):
    """A pointer to the copy that leaves irq alone keeps the error."""
    (tmp_path / "t.c").write_text(PROGRAMS["w1c_local_pointer"].replace("p->b.irq = 0;", write))
    r = subprocess.run([tcc, opt, "-c", "t.c", "-o", "t.o"], capture_output=True, text=True, cwd=tmp_path)
    assert r.returncode != 0 and "written back as it was read" in r.stderr, r.stderr
