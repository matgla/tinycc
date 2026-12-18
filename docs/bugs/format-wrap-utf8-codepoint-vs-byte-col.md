# tcc -format: `fw_scan` counts UTF-8 codepoints while `ft_write_tok` counts bytes, mis-indenting wrapped lines after UTF-8 text (not idempotent)

**Status:** open · **Severity:** correctness (tcc -format not idempotent) · **Found:** 2026-12-16 (review of fw_scan) · **Reported by:** Antigravity, 2026-12-16

## Summary
When formatting a line with a multi-byte UTF-8 string or identifier before an open `(` or `[`, `ft_sig` (via `ft_write_tok`) records `f->indent` using byte offsets (`st->col += n`), while `fw_scan` computes `o->col` using UTF-8 codepoint counts (`col += (c & 0xC0) != 0x80`). If a continuation line under that `(`/`[` exceeds `ColumnLimit`, `ft_wrap_long_lines` indents the wrapped line to the codepoint column on the first run, and the second format run moves it back to the byte column.

## Reproducer
Program: `out/p5_utf8_col.c` (`// judge: format`)
```c
// judge: format
#include <stdio.h>
__attribute__((noinline)) int foo(int a, int b, int c, int d, int e) {
  return a + b + c + d + e;
}
int main(void) {
  int long_var_aaa = 1, long_var_bbb = 2, long_var_ccc = 3, long_var_ddd = 4, long_var_eee = 5;
  int x = ((void)"αβγδεζηθικλμ", foo(1,
                                      long_var_aaa, long_var_bbb, long_var_ccc, long_var_ddd, long_var_eee));
  printf("%d\n", x);
  return 0;
}
```
Judge: `hit {"format": "not idempotent", ...}` (once vs twice):
```
once:
  int x = ((void)"αβγδεζηθικλμ", foo(1,
                                                 long_var_aaa, long_var_bbb,
                                     long_var_ccc, long_var_ddd, long_var_eee));

twice:
  int x = ((void)"αβγδεζηθικλμ", foo(1,
                                                 long_var_aaa, long_var_bbb,
                                                 long_var_ccc, long_var_ddd,
                                     long_var_eee));
```
Both built binaries print `15`.

## Root cause
Pass: none (tcc -format). `source/driver/tcc_format.c`: `fw_scan` (lines 2336, 2405) increments `col` by `(c & 0xC0) != 0x80` (UTF-8 codepoints), whereas `ft_write_tok` (line 968) increments `st->col += n` (bytes). On `"αβγδεζηθικλμ"` (12 two-byte UTF-8 characters = 24 bytes), `ft_sig` places `long_var_aaa` at byte column 49, while `fw_scan` records `k.o[1].col = 37`. Wrapping the continuation line after `long_var_bbb,` indents `long_var_ccc, ...` to column 37, which the second `tcc -format` run moves back to column 49.
Missing condition: `ft_write_tok` (and `ft_indent`/`ft_sig`) and `fw_scan` must use the same column width metric when recording bracket continuation columns.

## Regression lock
none

## Likely fix
Make `ft_write_tok` advance `st->col` by UTF-8 codepoint count (matching `fw_scan` and `ft_wrap_long_lines`), or have both use UTF-8 codepoint widths consistently across `ft_sig`, `ft_align_comments`, `fw_scan`, and `ft_wrap_long_lines`.

**Fix complexity:** M
