# `static const int d = &&b - &&a;` reads as 0: the front end folds the unresolved addend difference

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_opic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, cause)

## Summary
A label difference in a static initializer is written as the addend difference (0) and fixed up after the function
is generated (`label_diff_record`). A direct read of a `static const int` initialised this way is folded by the front
end to that placeholder 0. The same value read through a `volatile int *` or from a non-const array is right.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void h(int k){
  static void *t[2];
  static const int d = &&b - &&a;
  t[0] = &&a; t[1] = &&b;
  printf("%d\n", (int)((char*)t[1] - (char*)t[0]) == d);
  goto *t[k];
a: printf("a\n"); return;
b: printf("b\n");
}
int main(void){h(0); h(1); return 0;}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1 a 1 b` |
| tcc -O0, -O1, -O2, -Os | `0 a 0 b` |

IR before optimizations (-O0): `T0 <-- t[1] SUB t[0]` then `CMP T0,#0`: `d` is already the constant 0.
`out/l.c`: `rd == d` 0, `rd == *(volatile int *)&d` 1, `rd == e[0]` (non-const `static int e[2] = { &&b - &&a, ... }`) 1,
`d == 0` 1. `out/c.c` (last value line, `(char*)&&a + d == (char*)&&b`) shows it too.

## Root cause
Pass: none (front end).
source/frontend/gen/op/int.c:367-385 (`gen_opic`) leaves `label_diff_marker + addend difference` and
source/frontend/gen/init/initializer.c:1333-1338 writes the addend difference with a deferred fixup
(`label_diff_record`). Some front-end reader of a const scalar's initializer takes those bytes (0) for the value
before the fixup; which one was not traced (the `*&g` fold in expr/indir.c:107-150 skips relocated words but a
label-diff fixup is not an ELF relocation, and it only runs under nocode_wanted).
Missing condition: a const object whose initializer holds a pending label difference has no compile-time value.

## Regression lock
none

## Likely fix
Mark the symbol (e.g. `possibly_written` or a new flag) when `label_diff_record` is called for its bytes, and have the
const-scalar folds refuse it.

**Fix complexity:** S
