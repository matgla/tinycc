# Reading a `static const` integer initialised with an address gives the unrelocated bytes

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`static const uintptr_t ax = (uintptr_t)&x;` reads as the addend (0): a later use as a pointer goes to address 0.

## Reproducer
`out/a1.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
#include <stdint.h>
int x = 7;
static const uintptr_t ax = (uintptr_t)&x;
int main(void){ printf("%d\n", ax == (uintptr_t)&x); printf("%d\n", *(int *)ax); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `1 7` |
| tcc -O0, -O1, -O2, -Os | `0 -2145382456` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 2212-2283, the const-scalar fold excludes pointer types but copies `sec->data` of an integer object without looking for a relocation on those bytes.
Missing condition: no relocation overlaps the bytes the fold reads. (`string-fold-reads-unrelocated-const-bytes.md` is another reader; `label-diff-static-const-read-folds-to-zero.md` is the label-difference case, whose placeholder is no ELF relocation: a relocation test alone does not fix it.)

## Regression lock
none

## Likely fix
Before folding, refuse an object whose range has a relocation (and pending label-difference fixups).

**Fix complexity:** S
