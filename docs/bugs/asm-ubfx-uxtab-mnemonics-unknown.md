# Inline asm refuses `ubfx`, `uxtab`, `uxtah`, `sxtab`, `sxtah`: "known instruction expected"

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-14 (Sonnet review of `asm_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The mnemonics have no token, so `asm_opcode` ends in `default:`. `sbfx`, `uxtab16`, `sxtab16`
are accepted; their unsigned / word-sized siblings are not. GNU as assembles all five
(`ubfx r0, r1, #4, #8` = `f3c1 1007`, `uxtab` = `fa51 f082`, `sxtah` = `fa01 f082`,
`sxtab` = `fa41 f082`, `uxtah` = `fa11 f082`).

## Reproducer
out/ubfx.c and out/uxtab.c (judge verdict `error`):

```c
// expect: 67
#include <stdio.h>
__attribute__((noinline)) static unsigned f(unsigned x)
{
  unsigned r;
  __asm__("ubfx %0, %1, #4, #8" : "=r"(r) : "r"(x));
  return r;
}
int main(void)
{
  printf("%x\n", f(0x12345678u));
  return 0;
}
```

```c
// expect: 355 99
#include <stdio.h>
__attribute__((noinline)) static unsigned f(unsigned a, unsigned b)
{
  unsigned r;
  __asm__("uxtab %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}
__attribute__((noinline)) static unsigned g(unsigned a, unsigned b)
{
  unsigned r;
  __asm__("sxtah %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}
int main(void)
{
  unsigned x = f(100u, 0x1ffu);
  unsigned y = g(100u, 0xffffu);
  printf("%u %u\n", x, y);
  return 0;
}
```

| build | result |
|---|---|
| stated | `67` / `355 99` |
| tcc -O0, -O1, -O2, -Os | `asm_opcode: unknown token ...` / `error: known instruction expected` |

## Root cause
Pass: none (inline assembler). thumb-tok.h has no `DEF_ASM_BASE` for these names;
source/backend/arch/arm/thumb/arm-thumb-asm.c `asm_opcode` (lines 4453-4455 handle only `bfi`/`sbfx`; `default:` 4581-4587)
and thop_dsp_def.h (only the `*16` extend-and-add forms) have no case or entry.

Missing condition: every Thumb-2 mnemonic of the target must reach an encoder.

## Regression lock
none

## Likely fix
Add the tokens, a `ubfx` encoder next to `th_sbfx` (thop_bitfield.c; the code generator emits UBFX through its own path in arm-thumb-alu.c), and the four extend-and-add instructions
(with the optional `ror #8/16/24`) next to the `*16` ones.

**Fix complexity:** M
