# Inline asm operand on a bit-field of a big-endian `scalar_storage_order` struct reads and writes the wrong bits

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-24 (testing `asm goto` outputs to big-endian members) · **Reported by:** claude-sonnet-5-6

## Reproducer

```c
struct __attribute__((scalar_storage_order("big-endian"))) BE { int x; unsigned short h; unsigned bits : 12; };
struct BE s = {1, 0x0a0b, 0x123};
__asm__("add %0, %0, #1" : "+r"(s.bits));
printf("%x %x\n", s.h, s.bits);   /* tcc: 1a0b 123;  gcc: a0b 124 */
```

`s.bits++` in C is right.

## Root cause

A bit-field lvalue does not carry `sso_reversed`, so `asm_instr` (`source/frontend/tccasm.c`) does not redirect it,
and the asm's own bit-field load and store (`bf_pos`, `bf_size` in `asm_gen_code`,
`source/backend/arch/arm/thumb/arm-thumb-asm.c`) use the little-endian layout.

**Fix complexity:** M
