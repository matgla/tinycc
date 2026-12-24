"""Regression diagnostics for batch ag-20b.

Covers:
1. attr-requalify-drops-dealloc (-Wlifetime preserves owned(fclose) under __attribute__((malloc)))
2. catch-block-stale-stmt-diverges (catch block ending in declaration with nested catch is void)
3. compare-types-enum-errunion-slice-ignores-qualifiers (-Wdiscarded-qualifiers + yasc _Generic)
4. bounds-slice-8-pass-limit-drops-chain (-Warray-bounds=2 follows 10-step dependency chains)
5. bounds-slice-misses-unrelated-guard-false-positive (-Warray-bounds=2 prunes contradictory guards)
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
LEVELS = ["-O0", "-O1", "-O2", "-Os"]

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _compile(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(body)
    return subprocess.run(
        [str(TCC), "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


@pytest.mark.parametrize("opt", LEVELS)
def test_attr_requalify_preserves_dealloc(tmp_path, opt):
    src = """\
#pragma yasc
typedef struct FILE FILE;
void free(drop void *?owned p);
int fclose(drop FILE *owned(fclose) f);
FILE *?owned(fclose) mk(void) __attribute__((malloc));
void f(void) { free(mk()); }
"""
    proc = _compile(tmp_path, src, opt, "-Wlifetime")
    assert proc.returncode == 0, proc.stderr
    assert "released by fclose" in proc.stderr


def test_catch_block_ending_in_decl_does_not_diverge(tmp_path):
    src = """\
#pragma yasc
int puts(const char *);
!int f(int x) { if (x < 0) return error.Bad; return x; }
int g(int x) {
  int v = f(x) catch { puts("err"); int w = f(1) catch { return -1; }; };
  return v;
}
"""
    proc = _compile(tmp_path, src, "-O0")
    assert proc.returncode != 0, proc.stderr
    assert "void" in proc.stderr


def test_compare_types_enum_and_yasc_qualifiers(tmp_path):
    diag_src = """\
enum E { E_A = 1, E_B = 2 };
int f_enum(const enum E *p) { enum E *q = p; return (int)*q; }
"""
    proc = _compile(tmp_path, diag_src, "-O0", "-Wdiscarded-qualifiers")
    assert proc.returncode == 0, proc.stderr
    assert "discards 'const' qualifier" in proc.stderr or "discarded-qualifiers" in proc.stderr

    yasc_src = """\
#pragma yasc
typedef !int eu_t;
typedef []int sl_t;
int sel(eu_t *?view p1, const eu_t *?view p2, sl_t *?view s1, const sl_t *?view s2) {
  return _Generic(p1, eu_t *?view: 1, const eu_t *?view: 2, default: 0) * 1000 +
         _Generic(p2, eu_t *?view: 1, const eu_t *?view: 2, default: 0) * 100 +
         _Generic(s1, sl_t *?view: 1, const sl_t *?view: 2, default: 0) * 10 +
         _Generic(s2, sl_t *?view: 1, const sl_t *?view: 2, default: 0);
}
"""
    proc2 = _compile(tmp_path, yasc_src, "-O0")
    assert proc2.returncode == 0 and not proc2.stderr, proc2.stderr


@pytest.mark.parametrize("opt", LEVELS)
def test_bounds_slice_long_chain_and_contradictory_guard(tmp_path, opt):
    chain_src = """\
int f_chain9(int k) {
  int a[4] = {0, 1, 2, 3};
  int v0 = k ? 10 : 11;
  int v1 = v0 + 1;
  int v2 = v1 + 1;
  int v3 = v2 + 1;
  int v4 = v3 + 1;
  int v5 = v4 + 1;
  int v6 = v5 + 1;
  int v7 = v6 + 1;
  int v8 = v7 + 1;
  int v9 = v8 + 1;
  return a[v9];
}
"""
    p_chain = _compile(tmp_path, chain_src, opt, "-Warray-bounds=2")
    assert "outside array bounds" in p_chain.stderr or "array subscript" in p_chain.stderr

    guard_src = """\
int f_dead_guard(int flag) {
  int a[4] = {0, 1, 2, 3};
  if (flag < 0) {
    if (flag >= 0) {
      int *p = a;
      p += 10;
      return *p;
    }
  }
  return a[0];
}
"""
    p_guard = _compile(tmp_path, guard_src, opt, "-Warray-bounds=2")
    assert p_guard.returncode == 0 and "outside array bounds" not in p_guard.stderr, p_guard.stderr
