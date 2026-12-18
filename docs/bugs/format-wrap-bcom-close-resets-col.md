# tcc -format: wrapping after a mid-line `*/` indents the wrapped line to the wrong column (not idempotent)

**Status:** open · **Severity:** correctness (tcc -format not idempotent) · **Found:** 2026-12-16 (review of ft_wrap_long_lines) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a multi-line block comment ends mid-line before an unclosed `(` or `[`, `ft_wrap_long_lines` calls `fw_scan` on the remainder of the line (`j + 2` to `le`) with `col = 0` instead of the column at `j + 2`. Any bracket opened after `*/` records a too-small `o->col`, so wrapping a subsequent long continuation line indents it to the wrong column on the first run, and the second format run moves it back under the opener.

## Reproducer
Program: `out/p1_bcom_col.c` (`// judge: format`)
```c
// judge: format
#include <stdio.h>
__attribute__((noinline)) int foo(int a, int b, int c, int d, int e, int f) {
  return a + b + c + d + e + f;
}
int main(void) {
  int long_var_aaa = 1, long_var_bbb = 2, long_var_ccc = 3, long_var_ddd = 4, long_var_eee = 5;
  int x = /* multi
     comment */ foo(1,
                    long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd, long_var_eee);
  printf("%d\n", x);
  return 0;
}
```
Judge: `hit {"format": "not idempotent", ...}` (once vs twice):
```
once:
  int x = /* multi
     comment */ foo(1,
                    long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd,
     long_var_eee);

twice:
  int x = /* multi
     comment */ foo(1,
                    long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd,
                    long_var_eee);
```
Both built binaries print `16`.

## Root cause
Pass: none (tcc -format). `source/driver/tcc_format.c`: `ft_wrap_long_lines` (line 2509; sibling for directive lines at line 2483):
```c
fw_scan(s, ls, j + 2, le, 0, &k, 0, -1, &cut, &cut_col, &cmt, &bcom, -1, &cut_open);
```
Passing `0` for `col` causes `fw_scan` (line 2342) to store `o->col = col + 1` relative to `j + 2` (here 5) instead of relative to `ls` (here 20). On the next line, wrapping after `,` uses `k.o[0].col = 5`, while on the second `tcc -format` run `ft_sig` (`st->col` at line 1852) aligns `long_var_eee` to column 20.
Missing condition: `fw_scan` after a mid-line `*/` closing a multi-line block comment must start with the column width of `s[ls, j + 2)` rather than `0`.

## Regression lock
none

## Likely fix
Compute the column of `j + 2` from `ls` (consistent with `st->col` in `ft_write_tok`) and pass it instead of `0` as the `col` argument to `fw_scan` at line 2509 (and similarly at line 2483 if `k` is ever used there).

**Fix complexity:** S
