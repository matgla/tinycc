# A `"+r"` inline asm output bound to a bit-field wider than 32 bits is not handled

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-22 (variant test while fixing `asm-input-bitfield-not-extracted.md`) · **Reported by:** muse-glimmer

## Summary
A `"+r"` asm operand naming a bit-field wider than 32 bits (here a
34-bit `unsigned long long` field) cannot be represented in the single
general register the `"r"` constraint allocates.  At `-O1`, `-O2` and
`-Os` the program faults (HardFault); on the unfixed compiler `-O0`
also stopped with

```
mach_make_hi_half: 64-bit REG operand has invalid r1=-1 (r0=4) — register allocator must produce a valid pair
```

(and `-O0` passes after the epilogue deref fix for the
`asm-input-bitfield-not-extracted.md` fix).  Fields of at most 32 bits
in a 64-bit container (low word, high word, crossing the 32-bit
boundary) are handled; this report is only the wider-than-32 form.

## Reproducer
```c
#include <stdio.h>
struct Lbf64 { unsigned long long a:34; unsigned long long b:20; unsigned long long c:10; };
__attribute__((noinline)) int f(int v){
  struct Lbf64 s; s.a=v; s.b=77; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return (int)s.a*1000000 + s.b*1000 + s.c;
}
int main(void){ printf("%d %d\n", f(17), f(31)); return 0; }
```

| | output |
|---|---|
| gcc (C fallback) | `8077042 15077042` |
| tcc -O0 | `8077042 15077042` |
| tcc -O1/-O2/-Os | HardFault |

Regression test: `tests/ir_tests/1129_asm_plus_r_bitfield_over_32_bits.c`
(registered xfail against this report).

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-asm.c:asm_gen_code` epilogue
(`ST_HOME`, 64-bit bit-field): `mach_make_hi_half()` is called on a
`MACH_OP_REG` operand whose `r1` is unset because the home is a
dereference through a register, not a register pair.  The prolog
likewise loads only one word into the single `"r"` register, so a
field wider than 32 bits has no register representation at all.

## Regression lock
none

## Likely fix
Give a wider-than-32-bit bit-field operand a register pair (like a
64-bit constant input) and extract / insert both halves, or refuse
the operand with a diagnostic instead of miscompiling.  Do not fix
it by special-casing the reproducer's shift.
