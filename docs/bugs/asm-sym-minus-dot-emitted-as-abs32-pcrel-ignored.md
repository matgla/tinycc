# Assembler `.long sym - .` (sym in another section) is emitted as an absolute R_ARM_ABS32: the `pcrel` flag is ignored on ARM

**Status:** open · **Severity:** correctness (miscompile, wrong at every level; a nonzero offset is refused) · **Found:** 2026-12-11 (Sonnet review of `asm_expr_sum`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`asm_expr_sum` (source/frontend/tccasm.c:449-455) turns `extsym - <label in the current section>` into
`v -= offset; pcrel = 1` and keeps `pe->sym = extsym`. The ARM data directive emitter `gen_expr32`
(source/backend/arch/arm/thumb/arm-thumb-asm.c:198-209) never looks at `pcrel`: it emits `R_ARM_ABS32` for `extsym`
with addend `-offset`. The word then holds the address of `extsym` (offset 0), or, when the offset is not 0, the
build fails with "non-zero addend on REL architecture". GAS emits `R_ARM_REL32` and the word holds `extsym - .`.
(Only the x86_64 `gen_expr32`, x86_64-asm.c:496-504, reads `pcrel`.) A `0 + (sym - .)` also drops the flag: the `+`
branch (tccasm.c:414-420) copies `sym`, never `pcrel`.

## Reproducer
```c
#include <stdio.h>
const int ro[4] = {1,2,3,4};
__asm__(".section .dsa,\"aw\"\n.globl sa\nsa: .long (ro - .) + 0\n.section .dsb,\"aw\"\n.globl sb\nsb: .long 0 + (ro - .)\n.section .dsc,\"aw\"\n.globl sc\nsc: .long ro - .\n.text\n");
extern int sa, sb, sc;
__attribute__((noinline)) int dist(const void *p, const void *q){ return (int)((const char*)p - (const char*)q); }
int main(void){
 printf("%d\n", sa == dist(ro, &sa));
 printf("%d\n", sb == dist(ro, &sb));
 printf("%d\n", sc == dist(ro, &sc)); return 0;}
```

| | output |
|---|---|
| gcc, clang (-m32) | `1 1 1` |
| tcc -O0, -O1 | `0 0 0` |

Program `out/d2.c` (judge verdict `o0`; -O1 run with `tcc_run` by claude-opus-5-5). `out/c2.c` (`ro - .` and
`ro - . + 4` in .data): hosts 1, tcc -O0 and -O2 0. `out/c1.c`, `out/b1.c`, `out/c3.c`, `out/d1.c` (`ro - .` at a
nonzero section offset, or `1 + (ro - .)`): the hosts build them, tcc stops with "error: non-zero addend on REL
architecture" (judge verdict `error`).

## Root cause
Pass: none (assembler).
- source/frontend/tccasm.c:449-455 sets `pe->pcrel = 1` and keeps the symbol.
- source/backend/arch/arm/thumb/arm-thumb-asm.c:198-209 `gen_expr32` emits `R_ARM_ABS32` whenever `pe->sym` is set,
  without reading `pe->pcrel`.
- source/frontend/tccasm.c:414-420 (`+`) does not carry `e2.pcrel` into `pe`.

Missing condition: a PC-relative expression must be emitted with a PC-relative relocation (or refused).

## Regression lock
none

## Likely fix
In the ARM `gen_expr32`, when `pe->pcrel`, emit `R_ARM_REL32` with the addend `pe->v + ind` written into the word
(REL: the addend lives in the section data, as the x86_64 version does with `gen_addrpc32`). In the `+` branch keep
the `pcrel` of whichever operand has it. A `pcrel` operand to `gen_expr64` should be refused.

**Fix complexity:** M
