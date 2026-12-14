# asm cbz/cbnz to a forward `label+N` drops the N

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`cbz r, 7f + 2` branches to `7:` instead of two bytes past it. No diagnostic.

## Reproducer
Program `out/cbz.c`. Judge: o0. The hosts run a C model of the asm (`#else`); by the asm, `7f + 2` is `adds #100`,
so `f(0)` is 100.

| build | output |
|---|---|
| hosts (C model) | `100` `111` |
| tcc -O0, -O1, -O2, -Os | `110` `111` (branched to `7:`) |

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbz %1, 7f + 2\n\t"
                   "adds %0, %0, #1\n"
                   "7:\n\t"
                   "adds %0, %0, #10\n\t"
                   "adds %0, %0, #100\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 111 : 100;
#endif
  return r;
}
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  return 0;
}
```

## Root cause
Pass: none (assembler and linker). `source/backend/arch/arm/thumb/arm-thumb-asm.c` emits `th_cbz(op.reg, 0, sign)` (line 4047) with
`greloca(..., R_ARM_THM_JUMP6, 0)` (line 3958), so `e.v` is stored nowhere. `arm-link.c:relocate`, R_ARM_THM_JUMP6
(lines 277-297, offset at 286), reads no addend and ORs `val - addr - 4` into the instruction.
Missing condition: the addend of the cbz target expression must reach the branch offset.

## Regression lock
none

## Likely fix
Encode `e.v` in the cbz immediate (or reject a non-zero addend). In relocate, decode `i:imm5` from `orig`, add it,
and clear those bits before ORing. Note the encoded value must follow one convention in both places.

**Fix complexity:** M
