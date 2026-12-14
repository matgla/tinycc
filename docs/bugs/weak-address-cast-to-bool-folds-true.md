# A cast of a weak symbol's address to `_Bool` folds to 1, also when the symbol is undefined

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of gen_cast) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`_Bool b = &w;` / `(_Bool)wf` with `w`, `wf` declared `__attribute__((weak))` and never defined gives 1. The address is null, so the value is 0.

## Reproducer
`out/weakb.c`:

```c
#include <stdio.h>
extern int w __attribute__((weak));
extern void wf(void) __attribute__((weak));
int main(void)
{
  _Bool a = (_Bool)&w;
  _Bool b = wf;
  int c = (_Bool)&w;
  printf("%d\n", a);
  printf("%d\n", b);
  printf("%d\n", c);
  return 0;
}
```

clang/gcc: `0 0 0`. tcc -O0, -O1, -O2, -Os: `1 1 1` (judge verdict `o0`; the other levels run with `tcc_run`).
Only the cast folds: `&w != 0`, `!&w`, `&w ? 1 : 0`, `if (wf)` and `&w && 1` give the right 0/1 (run at -O0 and -O1);
`(_Bool)arr` of a weak `int arr[]` and `(_Bool)(&w + 0)` are wrong too.

## Root cause
Pass: none (front end). `source/frontend/gen/type/cast.c:1074-1080` (`gen_cast`): any `VT_CONST | VT_SYM` operand becomes the constant 1.

Missing condition: the address of a symbol is known to be non-null only when the symbol is not weak.

## Likely fix
Skip the fold when `vtop->sym->a.weak`, and let `gen_test_zero` emit the comparison (`&w != 0` is compiled right today). `#pragma weak` after the use is a further case.

**Fix complexity:** S
