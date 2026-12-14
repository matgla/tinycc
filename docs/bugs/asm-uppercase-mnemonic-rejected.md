# Inline asm rejects upper-case mnemonics (`ADD`, `IT HI`, `ADDHI`): "known instruction expected"

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-11 (review of thumb_parse_token_suffix) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as for ARM accepts upper-case mnemonics (`ADD r0, r1, r2`, `ADDHI`, `IT HI`). tcc's Thumb inline asm
refuses them. The suffix parser was written for case-insensitive input (`.W`/`.N` are tested at
arm-thumb-asm.c:1787,1791) but the mnemonic and condition tables are lower case only.

## Reproducer
`out/a3.c` (first function, `__asm__ volatile("ADD %0, %1, %2" ...)`) and `out/b3.c`:
```c
__attribute__((noinline)) int m1(int a, int b){ int r=0;
  __asm__ volatile("cmp %1, %2\n\tIT HI\n\tADDHI %0, %1, #2" : "+r"(r) : "r"(a),"r"(b) : "cc"); return r; }
```
| compiler | result |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb (GNU as) | assembles (stated output `9 4`) |
| tcc -O0 / -O1 / -O2 / -Os | `error: known instruction expected` (stderr also `asm_opcode: unknown token IT`) |

Lower-case spelling builds and runs correctly (out/a1.c, out/a2.c).

## Root cause
arm-thumb-asm.c: thumb_parse_token_suffix (1738) / get_base_instruction_name (1637) compare the token text
with strncmp against the lower-case `cond_names`, and the base is looked up with tok_alloc_const(base_buf)
unchanged, so "ADD" never reaches TOK_ASM_add; "ADDHI" is not split either.

Pass: none (inline assembler).

Missing condition: the token text must be lower-cased before the condition split and the base lookup.

## Regression lock
none

## Likely fix
Copy token_str to a lower-cased local buffer at the top of thumb_parse_token_suffix (the known-mnemonic
check then also has to run on the lower-cased base token), and use it in get_base_instruction_name.

**Fix complexity:** S
