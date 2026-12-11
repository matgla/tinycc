# asm `adr` / `ldr` literal to an already-defined `label+N` drops the N

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A backward PC-relative reference `5b + 4` addresses `5:`. The forward form is right (`out/fwd.c`).

## Reproducer
Program `out/back.c`. Judge: o0. The hosts run a C model of the asm (`#else` branch); the expected values follow from
the asm: `5b + 4` is the word 22, `5b + 8` the word 33, so `22 + 33*100 = 3322`.

| build | output |
|---|---|
| hosts (C model) | `3322` |
| tcc -O0, -O1, -O2, -Os | `1111` (both loads read the word at `5:`) |

```c
#include <stdio.h>
__attribute__((noinline)) unsigned f(int a)
{
  unsigned r, u;
#ifdef __arm__
  __asm__ volatile("b 6f\n\t"
                   ".balign 4\n"
                   "5:\n\t"
                   ".word 11, 22, 33, 44\n"
                   "6:\n\t"
                   "ldr.w %0, 5b + 4\n\t"
                   "adr.w %1, 5b + 8\n\t"
                   "ldr %1, [%1]\n"
                   : "=&r"(r), "=&r"(u));
#else
  r = 22; u = 33;
#endif
  return r + u * 100 + a;
}
int main(void)
{
  printf("%u\n", f(0));
  return 0;
}
```

## Root cause
Pass: none (assembler; no relocation is made, so `relocate` is not involved). In `source/backend/arch/arm/thumb/arm-thumb-asm.c`, the `asm_sym_here`
branches compute `jump_addr = esym->st_value - aligned_ind - 4` without `e.v`: `thumb_adr_opcode` (line 2042),
`thumb_single_memory_transfer_literal_opcode` (line 2381), `thumb_cache_preload_opcode` (line 2462, by
reading only).
Missing condition: the offset to a symbol defined here must include the expression's addend.

## Regression lock
none

## Likely fix
Add `e.v` in the three places, as the b/bl path does (`e.v + esym->st_value`).

**Fix complexity:** S
