# x86_64 inline asm: `movq $0xffffffff, %reg` loads 0xffffffffffffffff (an immediate in [2^31, 2^32) stays IM32 and is sign-extended)

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-10 (Sonnet review of `parse_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An immediate with a value in [2^31, 2^32) given to a 64-bit instruction is encoded as a sign-extended imm32.
`movq $0xffffffff, %rax` loads -1 instead of 0xffffffff; `movq $0x80000000, %rax` loads 0xffffffff80000000.
GNU as encodes both as `movabs` (`48 b8 imm64`).

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) unsigned long f(unsigned long x){ unsigned long r=x; __asm__("movq $0xffffffff, %0":"=r"(r)); return r;}
__attribute__((noinline)) unsigned long g(unsigned long x){ unsigned long r=x; __asm__("movq $0x80000000, %0":"=r"(r)); return r;}
__attribute__((noinline)) unsigned long h(unsigned long x){ unsigned long r=x; __asm__("movq $0x123456789, %0":"=r"(r)); return r;}
int main(void){ printf("%lx\n", f(1)); printf("%lx\n", g(1)); printf("%lx\n", h(1)); return 0;}
```
(out/a2.c; out/b3.c, `movq $0xffffffff,%rax; movl $0xffffffff,%eax; addq`, gives 4294967294, hosts 8589934590.)

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `ffffffff` `80000000` `123456789` |
| x86_64-tcc -O0, -O1, -O2, -Os | `ffffffffffffffff` `ffffffff80000000` `123456789` |

## Root cause
Pass: none (x86_64 inline assembler).
`source/backend/arch/x86_64/x86_64-asm.c: parse_operand`, lines 439-440: the type becomes `OP_IM64` only when the
value fits neither int32 nor uint32, so 0x80000000..0xffffffff keeps `OP_IM32`. In `asm_opcode` the IM64->REG64
`mov` form (opcode 0xb0) is skipped at lines 819-822 because the type is not `OP_IM64`, and the `c7 /0` form is
taken; at lines 1154-1160 the size-3 operand with no IM64 bit is emitted as imm32, which the CPU sign-extends.
Missing condition: for a 64-bit operand size an immediate is IM32 only if it equals `(int32_t)v`.

## Regression lock
none

## Likely fix
Keep the uint32 range as IM32 only for 32-bit-or-narrower use: in parse_operand mark values with
`v != (int32_t)v` as also needing IM64 (e.g. set `OP_IM64` alongside `OP_IM32`), and in the matcher reject IM32 for
s == 3 when `v != (int32_t)v`, so `mov` picks the movabs form and other 64-bit ops report the immediate out of range
(as gas does).

**Fix complexity:** M
