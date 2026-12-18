# `tir_write_decls` truncates long `__asm__("...")` labels in `lb[300]` mid-string

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tir_write_decls` formats a symbol's `__asm__("...")` label into a fixed `char lb[300]` buffer using `snprintf`. When `s->asm_label` is 290 characters or longer, `snprintf` truncates the closing `")` and leaves an unterminated string literal in the saved IR file, which the loader rejects.

## Reproducer
`out/b_long_asm_label.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

extern int helper(int x) __asm__("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");

int helper(int x) { return x + 1; }

__attribute__((noinline)) int f(int x)
{
  return helper(x) + 2;
}

int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```
Saved `f.c` line 2 ends mid-string: `extern int helper(int) __asm__("aaa...aaa;`
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:2: error: missing terminating " character`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_write_decls` (lines 940-942) formats `s->asm_label` into `char lb[300]` via `snprintf(lb, sizeof lb, " __asm__(\"%s\")", get_tok_str(s->asm_label, NULL))` without checking for truncation.
Missing condition: writing an `__asm__` label must emit the complete label string without truncation.

## Regression lock
none

## Likely fix
Emit `" __asm__(\"%s\")"` directly to `w->out` via `fprintf` when `s->asm_label` is nonzero (eliminating the fixed `lb[300]` buffer).

**Fix complexity:** S
