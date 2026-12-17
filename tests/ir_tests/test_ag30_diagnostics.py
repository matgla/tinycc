import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
ROOT = CURRENT_DIR.parent.parent
TCC = ROOT / "armv8m-tcc"
INC = ROOT / "include"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

FMT_PRELUDE = """\
typedef unsigned int size_t;
typedef int wchar_t;
int pf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int sf(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));
struct BigSret { int a[8]; };
struct BigSret sret_pf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
"""


def _compile_bytes(tmp_path, name, data: bytes, *flags):
    p = tmp_path / name
    p.write_bytes(data)
    obj = tmp_path / f"{p.stem}.o"
    return subprocess.run(
        [str(TCC), "-B", str(ROOT), "-c", str(p), "-o", str(obj), *flags],
        capture_output=True,
        text=True,
        timeout=10,
    )


def test_pp_formfeed_vtab_whitespace(tmp_path):
    src = b'#define S(x) #x\nconst char *a = S(p\x0cq);\nconst char *b = S(r\x0bs);\n'
    p = tmp_path / "ws.c"
    p.write_bytes(src)
    proc = subprocess.run([str(TCC), "-E", str(p)], capture_output=True, text=True, timeout=10)
    assert proc.returncode == 0, proc.stderr
    assert '"p q"' in proc.stdout, proc.stdout
    assert '"r s"' in proc.stdout, proc.stdout


def test_pp_paste_line_comment_bounded(tmp_path):
    proc = _compile_bytes(tmp_path, "paste.c", b"#define A /##/=\nint x = 1 A 2;\n")
    # Must terminate quickly with a diagnostic, not hang or OOM.
    assert proc.returncode != 0
    assert "does not give a valid preprocessing token" in proc.stderr


def test_pp_utf8_bom_skipped(tmp_path):
    hdr = tmp_path / "bom.h"
    hdr.write_bytes(b"\xef\xbb\xbf#define FROM_BOM_HDR 42\n")
    src = b'\xef\xbb\xbf' + f'#include "{hdr}"\nint f(void) {{ return FROM_BOM_HDR; }}\n'.encode("utf-8")
    proc = _compile_bytes(tmp_path, "bom.c", src)
    assert proc.returncode == 0, proc.stderr


def test_format_cond_arms_beyond_eight(tmp_path):
    src = (
        FMT_PRELUDE
        + """\
void f(int c, int x) {
  pf(c == 0 ? "%d" : c == 1 ? "%d" : c == 2 ? "%d" : c == 3 ? "%d" :
     c == 4 ? "%d" : c == 5 ? "%d" : c == 6 ? "%d" : c == 7 ? "%d" :
     c == 8 ? "%s" : "%s", x);
}
"""
    ).encode()
    proc = _compile_bytes(tmp_path, "cond9.c", src, "-Wformat")
    assert "expects argument of type 'char *'" in proc.stderr


def test_format_not_idempotent_comment_after_else():
    inp = "void f(int a) {\n  int r = 0;\n  if (a) r++; /* c2 */ else /* c3 */ r--;\n}\n"
    p1 = subprocess.run([str(TCC), "-format"], input=inp, capture_output=True, text=True, timeout=10)
    assert p1.returncode == 0, p1.stderr
    p2 = subprocess.run([str(TCC), "-format"], input=p1.stdout, capture_output=True, text=True, timeout=10)
    assert p2.returncode == 0, p2.stderr
    assert p1.stdout == p2.stdout, (p1.stdout, p2.stdout)


def test_format_off_closed_on_same_line():
    inp = "/* tcc-format off */\nint   x=1; /* tcc-format on */ int y=2;\n"
    p1 = subprocess.run([str(TCC), "-format"], input=inp, capture_output=True, text=True, timeout=10)
    assert p1.returncode == 0, p1.stderr
    assert p1.stdout.count("tcc-format on") == 1, p1.stdout
    assert p1.stdout.count("int y=2;") == 1, p1.stdout


def test_format_printf_n_and_wide_strings(tmp_path):
    src = (
        FMT_PRELUDE
        + """\
void f(char *cp, wchar_t *wp, int *ip) {
  pf("%n", cp);
  pf("%ls", cp);
  pf("%S", cp);
  sf("%ls", cp);
  sf("%C", cp);
  pf("%n", ip);
  pf("%ls", wp);
  sf("%ls", wp);
  sf("%C", wp);
}
"""
    ).encode()
    proc = _compile_bytes(tmp_path, "wstr.c", src, "-ccompat", "-Wformat")
    assert "expects argument of type 'int *'" in proc.stderr
    assert proc.stderr.count("expects argument of type 'wchar_t *'") == 4, proc.stderr
    assert "has type 'char *'" in proc.stderr
    # The matching ones (wp, ip) must NOT warn: only 5 mismatches total.
    assert proc.stderr.count("expects argument of type") == 5, proc.stderr


def test_format_scanf_m_and_dollar_twice(tmp_path):
    src = (
        FMT_PRELUDE
        + """\
void f(char *cp, char **cpp, int *ip) {
  sf("%ms", cp);
  sf("%ms", cpp);
  sf("%md", ip);
  sf("%1$d %1$d", ip);
}
"""
    ).encode()
    proc = _compile_bytes(tmp_path, "scfm.c", src, "-ccompat", "-Wformat")
    assert "expects argument of type 'char **', but argument 2 has type 'char *'" in proc.stderr
    assert proc.stderr.count("expects argument of type") == 1, proc.stderr
    assert "'m' flag used with '%d' in scanf format" in proc.stderr
    assert "format argument 1 used more than once in scanf format" in proc.stderr


def test_format_sret_call_off_by_one(tmp_path):
    src = (
        FMT_PRELUDE
        + """\
void f(int x) {
  (void)sret_pf("%s", x);
  (void)sret_pf("%d", x);
}
"""
    ).encode()
    proc = _compile_bytes(tmp_path, "sret.c", src, "-Wformat")
    assert "format '%s' expects argument of type 'char *', but argument 2 has type 'int'" in proc.stderr
    assert proc.stderr.count("expects argument of type") == 1, proc.stderr


def test_switch_value_uninitialized_line(tmp_path):
    src = b"""\
volatile int g;
int f(void) {
  int sw;
  switch (sw) {
  case 1: g = 1; break;
  default: g = 2; break;
  }
  return 0;
}
"""
    for opt in ("-O0", "-O1", "-O2", "-Os"):
        proc = _compile_bytes(tmp_path, "swu.c", src, "-ccompat", opt, "-Wuninitialized")
        assert ":4: warning: 'sw' is used uninitialized" in proc.stderr or ":4: error: 'sw' is used uninitialized" in proc.stderr, (opt, proc.stderr)

