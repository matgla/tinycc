# Several `_Alignas` on one declaration: the last one wins, not the strictest; `_Alignas(0)` clears an earlier one

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C11 6.7.5p6: with several alignment specifiers the strictest one applies, and `_Alignas(0)` has no effect.
`parse_btype_body` stores each `_Alignas` into `ad->a.aligned`, overwriting the previous value, so
`_Alignas(16) _Alignas(4)` gives alignment 4 and `_Alignas(16) _Alignas(0)` gives none (`exact_log2p1(0)` is 0).
Struct layout and global placement follow the wrong alignment.

## Reproducer
```c
#include <stdio.h>
#include <stddef.h>
struct S { char c; _Alignas(16) _Alignas(4) char d; };
struct T { char c; _Alignas(16) _Alignas(0) char d; };
int main(void) { printf("%d %d\n", (int)offsetof(struct S, d), (int)offsetof(struct T, d)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `16 16` |
| tcc -O0, -O1, -O2, -Os | `4 1` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/al.c` (globals, judge verdict `o0`: `&15` of the four
globals is `0 4 5 6`, host all 0) and the first two lines of `out/c.c` come from the same overwrite (c.c's
`__alignof__` of a local is also hit by alignof-of-local-ignores-declared-alignment.md).

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/btype.c:238-240: `case TOK_ALIGNAS: ad->a.aligned = btype_alignas(); continue;`
- btype.c:95: `btype_alignas` returns `exact_log2p1(n)`, 0 for `_Alignas(0)`.
Missing condition: a new alignment is stored only if it is stricter than the one already in `ad->a.aligned`.

## Regression lock
none

## Likely fix
`{ int a = btype_alignas(); if (a > ad->a.aligned) ad->a.aligned = a; }`

**Fix complexity:** S
