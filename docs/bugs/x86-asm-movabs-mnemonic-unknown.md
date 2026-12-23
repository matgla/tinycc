# x86_64 asm: `movabs` / `movabsq` is an unknown opcode

**Status:** closed (fixed 2026-12-24: `asm_opcode` in `x86_64-asm.c` aliases `movabs[bwlq]` to `mov[bwlq]`; verified `movabsq $0x123456789abcdef, %0` prints `123456789abcdef`) · **Severity:** rejects-valid · **Found:** 2026-12-11 (Sonnet review of `subst_asm_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
x86_64-tcc's assembler has no `movabs` mnemonic (GNU as: `mov` with a 64-bit immediate or a 64-bit absolute
address, opcodes `REX.W B8+r` / `A0-A3`). Inline asm or `.s` files that spell it out are refused, at every level.

## Reproducer
`out/g1.c` (also out/a1.c, out/d1.c with `"i"` operands):
```c
// expect: 123456789abcdef
#include <stdio.h>
int main(void){ unsigned long long x; __asm__("movabsq $0x123456789abcdef, %0":"=r"(x)); printf("%llx\n", x); return 0;}
```

| compiler | output |
|---|---|
| gcc, clang | `123456789abcdef` |
| x86_64-tcc -O0, -O1, -O2 | `error: unknown opcode 'movabsq'` |

## Root cause
Pass: none (assembler opcode table).
`source/backend/arch/x86_64/x86_64-asm.h` / `i386-asm.h` define no `movabs` entry, so `asm_opcode`
(`source/backend/arch/x86_64/x86_64-asm.c:887`) reports "unknown opcode". `mov` with a constant that does not fit
32 bits already picks the `B8+r imm64` form (docs/bugs/x86-asm-imm-u32-range-sign-extended-in-64bit-op.md line 39).

Missing condition: the GNU mnemonic `movabs[bwlq]` must be accepted as an alias of that 64-bit `mov` form.

## Regression lock
None.

## Likely fix
Add `movabs` (with the BWLQ suffixes) to the x86_64 opcode table as `mov` restricted to the imm64 → reg and
moffs64 ↔ accumulator forms, or map the token to `mov` with the 64-bit immediate forced.

**Fix complexity:** S
