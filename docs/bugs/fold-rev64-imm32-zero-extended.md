# `__builtin_bswap64` of a propagated negative constant loses the sign extension at -O1 and up

**Status:** open · **Severity:** correctness (miscompile, -O1/-O2/-Os) · **Found:** 2026-12-07 (review of `gen_bswap`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When constant propagation turns the REV64 operand into a 32-bit immediate holding a negative value, `fold_rev64`
widens it with zeros.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) unsigned long long k4(void){ int c=-3; return __builtin_bswap64(c); }
int main(void){ printf("%llx\n",k4()); return 0; }
```

| | output |
|---|---|
| gcc, clang, tcc -O0 | `fdffffffffffffff` |
| tcc -O1, -O2, -Os (judge `hit`) | `fdffffff00000000` |

The same with `signed char c=-3`. Programs: `out/j.c`, `out/l.c`, `out/g.c`.

## Root cause
Pass: ssa:fold (not disableable by TCC_DISABLE_PASS; shown by `-dump-ir-passes=all` at -O1: before ssa:fold the REV64
reads `#-3`, after it the function is `T0 <-- #-144115192370823168 [ASSIGN]` = 0xfdffffff00000000). source/opt/ssa/scalar/fold.c:1408, `fold_rev64`:
`(uint64_t)(uint32_t)src1.u.imm32` for IROP_TAG_IMM32.
Missing condition: an IMM32 operand of a 64-bit op is widened by its signedness, not always with zeros.

## Regression lock
none

## Likely fix
Read the immediate with the signedness-aware helper (`irop_get_imm64_ex`) for both tags, after checking how it treats
`is_unsigned`.

**Fix complexity:** S
