# tcc -format: wrapping inside `(` followed by a trailing comment uses `(`+1 instead of `ContinuationIndentWidth` (not idempotent)

**Status:** open · **Severity:** correctness (tcc -format not idempotent) · **Found:** 2026-12-16 (review of ft_wrap_long_lines) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a line ends with an unclosed `(` or `[` followed by a trailing `//` or `/* ... */` comment, `ft_sig` / `ft_line_indent` indent the next line by `indent + ContinuationIndentWidth`. In `ft_wrap_long_lines`, however, `cmt` is 1 and `s[le - 1]` is the end of the comment, so line 2563 skips updating `k.o[k.n - 1].col` and leaves it at `col + 1` (right after `(`). Wrapping a subsequent long continuation line then indents to `col + 1` on the first run, and the second format run moves it back to `indent + ContinuationIndentWidth`.

## Reproducer
Program: `out/p3_opener_cmt.c` (`// judge: format`)
```c
// judge: format
#include <stdio.h>
__attribute__((noinline)) int very_long_func_name(int a, int b, int c, int d, int e) {
  return a + b + c + d + e;
}
int main(void) {
  int long_var_aaa = 1, long_var_bbb = 2, long_var_ccc = 3, long_var_ddd = 4, long_var_eee = 5;
  int x = very_long_func_name( // comment
      long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd, long_var_eee + 100000000);
  printf("%d\n", x);
  return 0;
}
```
Judge: `hit {"format": "not idempotent", ...}` (once vs twice):
```
once:
  int x = very_long_func_name( // comment
      long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd,
                              long_var_eee + 100000000);

twice:
  int x = very_long_func_name( // comment
      long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd,
      long_var_eee + 100000000);
```
Both built binaries print `100000015`.

## Root cause
Pass: none (tcc -format). `source/driver/tcc_format.c`: `ft_wrap_long_lines` (line 2563):
```c
if (!cmt && le > a && (s[le - 1] == '(' || s[le - 1] == '[') && k.n > 0 && k.n <= FW_DEPTH)
  k.o[k.n - 1].col = indent + st->style.cont;
```
In `very_long_func_name( // comment`, `ft_sig` sees no significant token after `(` on the line, so `f->indent` stays `-1` and `ft_line_indent` (line 1523) sets `f->indent = f->base + st->style.cont` (column 6). In `ft_wrap_long_lines`, `cmt` is set to 1 by the trailing comment and `s[le - 1]` is `'t'`, so `k.o[0].col` remains `30` (`col + 1` after `(`). Wrapping the next line after `,` uses column 30 on run 1, while run 2 moves it back to column 6.
Missing condition: when the last non-comment, non-blank character on a line is an unclosed `(` or `[`, `k.o[k.n - 1].col` must be updated to `indent + st->style.cont` even if a trailing comment follows on the same line.

## Regression lock
none

## Likely fix
Track the end of non-comment code on the line (ignoring trailing single-line `//` and `/* ... */` comments and blanks) when checking whether the line ends with `(` or `[`, rather than requiring `!cmt` and testing `s[le - 1]`.

**Fix complexity:** S
