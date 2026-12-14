# `c ? 0 : (void *)0` has type `int` instead of `void *`

**Status:** open · **Severity:** correctness (wrong type, -O0 included) · **Found:** 2026-12-07 (review of combine_types) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When both arms are null pointer constants and only one has pointer type, the result must be that pointer type. `combine_types` tests `is_null_pointer(op2)` first and takes `type1`, the integer.

## Reproducer
Program: out/n_nullmin.c (judge: o0)
```c
#include <stdio.h>
__attribute__((noinline)) static int run(int c) { return _Generic((c ? 0 : (void *)0), void *: 1, int: 2, default: 3); }
int main(void) { printf("%d\n", run(1)); return 0; }
```
hosts: `1`; tcc -O0 and -O1: `2`. Also line 1 of `out/e_nullgen.c`. The swapped order `c ? (void *)0 : 0` is right (out/e_nullgen.c).

## Root cause
Pass: none (front end). `source/frontend/gen/type/compare.c:753`, `combine_types`.
Missing condition: the operand treated as "the null pointer constant" must not be preferred over the only operand with pointer type.

## Likely fix
At 753 require `bt1 == VT_PTR` (and at 755 `bt2 == VT_PTR`), so the other branch is taken.

**Fix complexity:** S
