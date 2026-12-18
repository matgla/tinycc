# TCC_IR_SAVE truncates long parameter lists in `tir_decl_str` and `tir_write_decls` into broken C syntax

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tir_decl_str` assembles a function declarator and its parameter list into fixed-size stack buffers (`char d[1024]`, `char pb[512]`) and `tir_write_decls` writes external declarations into `char db[1024]` using truncating `pstrcpy`/`pstrcat`. When a function signature exceeds 1023 bytes (for example, 30 parameters of a qualified pointer type), the closing `)` is cut off and the saved IR file fails to compile.

## Reproducer
`out/b_long_param_list.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

typedef const volatile unsigned long long *cvullp_t;

__attribute__((noinline)) int f(
  cvullp_t a0, cvullp_t a1, cvullp_t a2, cvullp_t a3, cvullp_t a4,
  cvullp_t a5, cvullp_t a6, cvullp_t a7, cvullp_t a8, cvullp_t a9,
  cvullp_t b0, cvullp_t b1, cvullp_t b2, cvullp_t b3, cvullp_t b4,
  cvullp_t b5, cvullp_t b6, cvullp_t b7, cvullp_t b8, cvullp_t b9,
  cvullp_t c0, cvullp_t c1, cvullp_t c2, cvullp_t c3, cvullp_t c4,
  cvullp_t c5, cvullp_t c6, cvullp_t c7, cvullp_t c8, cvullp_t c9)
{
  return (int)(*a0 + *c9);
}

int main(void)
{
  unsigned long long v = 7;
  printf("%d\n", f(&v, &v, &v, &v, &v, &v, &v, &v, &v, &v,
                   &v, &v, &v, &v, &v, &v, &v, &v, &v, &v,
                   &v, &v, &v, &v, &v, &v, &v, &v, &v, &v));
  return 0;
}
```
Saved `main.c` line 2 ends with `..., volatile const uns;`.
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `main.c:2: error: ',' expected (got ";")`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_decl_str` (lines 302-317, `char d[1024], pb[512]`) and `tir_write_decls` (line 908, `char db[1024]`) truncate silently via `pstrcpy`/`pstrcat`.
Missing condition: formatting a declaration must not truncate the type or parameter list without resizing the buffer or reporting `unsupported`.

## Regression lock
none

## Likely fix
Use a dynamically grown `CString` (or `open_memstream`) in `tir_decl_str` / `tir_write_decls` instead of fixed-size stack buffers.

**Fix complexity:** M
