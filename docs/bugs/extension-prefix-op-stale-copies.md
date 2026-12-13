# `__extension__ -z` / `__extension__ &x` take stale copies of the prefix operators

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`unary()` implements `* ! ++ -- - ~ + &` itself. `__extension__` is not in that switch, so the operator after it goes to older duplicate arms in `unary_primary`. `-` on a `_Complex float` negates only the real part, and `&` does not ask for the lvalue to be kept, so a const element's address becomes `&ca[0]`.

## Reproducer
`out/x1.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
static const int ca[3] = {11, 22, 33};
static const int *p = __extension__ &ca[2];
int main(void){ const int *q = __extension__ &ca[1]; printf("%d %d\n", *p, *q); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `33 22` |
| tcc -O0, -O1, -O2, -Os | `11 22` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 249-342 (`*`, `&`, `!`, `~`, `+`) and 1942-1968 (`++`, `--`, `-`), reached only from `case TOK_EXTENSION` (line 62). `out/e2.c`: `__extension__ -z` gives `-1.5 1.5`, hosts `-1.5 -2.5`. The `&` arm also lacks `unary_addr_operand`, the reverse-storage-order error, `defer_addrtaken`, objsize and `ssp_note_frame_use` (read, not run). `out/ext2.c`: on a `_Complex
double`, `__extension__ -z` gives a garbage imaginary part (`-1 -3.29e-311` at -O0, hosts `-1 -2`); `-z` is right.
In `unary.c` `-` calls `gen_complex_negate` for a floating complex (unary.c:1394), the copy at 1958 only `gen_opif(TOK_NEG)`.
The `&` arm parses its operand without `unary_addr_operand`, so `indir_keep_lvalue` stays 0 and the element is folded
(the flag of `paren-address-of-const-element-loses-offset.md`, a different way to lose it: its fixes need not cover this arm).
Missing condition: an operator means the same with and without `__extension__` before it.

## Regression lock
none

## Likely fix
Skip `TOK_EXTENSION` at the top of `unary()` (or `next(); unary(); goto done`) and delete the duplicate arms.

**Fix complexity:** S
