# x86_64 asm `bswap %rax` (no size suffix) is refused: "bad operand with opcode 'bswap'"

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-10 (Sonnet review of `asm_parse_reg`) · **Reported by:** Sonnet 5.5 (Claude Code) (program out/b2.c), claude-opus-5-5 (reduction, verification)

## Summary
GNU as, gcc and clang take `bswap` on a 64-bit register without the `q` suffix (the size comes from the register).
x86_64-tcc only takes `bswapq %rax`; `bswap %rax`, `bswap %r13`, `bswap %rsi` stop with
`bad operand with opcode 'bswap'` (in inline asm and in top-level asm). `bswap %eax` and `bswap %r13d` work.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) unsigned long long sw(unsigned long long v)
{
  __asm__("bswap %0" : "+r"(v));
  return v;
}
int main(void)
{
  printf("%llx\n", sw(0x1122334455667788ULL));
  return 0;
}
```
(out/bswap64.c)

| | result |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan | `8877665544332211` |
| x86_64-tcc -O0 (every level: assembler) | `bswap64.c:5: error: bad operand with opcode 'bswap'` |

Judge verdict `error`. The pack's out/b2.c (top-level asm with `bswap %r13`) fails the same way.

## Root cause
Pass: none (x86_64 assembler opcode table).
source/backend/arch/x86_64/x86_64-asm.h:401: `DEF_ASM_OP1(bswap, 0x0fc8, 0, OPC_REG, OPT_REG32 )` — the suffix-less
form allows only 32-bit registers; the 64-bit form exists only as `bswapq` (line 403, `OPC_REG | OPC_48, OPT_REG64`).
Missing condition: `bswap` with a 64-bit register operand must select the REX.W form.

## Regression lock
none

## Likely fix
Add `DEF_ASM_OP1(bswap, 0x0fc8, 0, OPC_REG | OPC_48, OPT_REG64 )` (or give the suffix-less entry the
`OPT_REG32 | OPT_REG64` operand class with size inference, as other OPC_48 instructions do).

**Fix complexity:** S
