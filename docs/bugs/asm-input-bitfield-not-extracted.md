# A `"+r"` inline asm output bound to a bit-field is loaded as its whole container word, not the field

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-22 (variant test while fixing `asm-output-narrow-lvalue-stored-as-word.md`) · **Reported by:** muse-glimmer

## Summary
When a read/write (`"+r"`) asm operand names a bit-field, the prolog loads the
whole containing word into the operand register instead of extracting the
field (shift/mask). A body that operates on the register as if it held the
field value therefore sees neighbouring fields' bits: e.g. `lsrs %0, %0, #1`
shifts the neighbour's bit into the field. The output store itself now inserts
the result back with BFI (`asm-output-narrow-lvalue-stored-as-word.md`), so
bodies that only add a small constant happen to look right; a shift, or any
operation mixing field and neighbour bits, does not.

## Reproducer
```c
#include <stdio.h>
struct Lbf { unsigned int a:5; unsigned int b:20; unsigned int c:7; };
__attribute__((noinline)) int plus_bf_shr(int v){
  struct Lbf s; s.a=v; s.b=77; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return s.a*1000000 + s.b*1000 + s.c;
}
int main(void){
  printf("%d %d\n", plus_bf_shr(17), plus_bf_shr(31));
  return 0;
}
```

| | output |
|---|---|
| gcc | `8077042 15077042` |
| tcc -O0 (also -O1/-O2/-Os) | `24077042 31077042` |

Regression test: `tests/ir_tests/1113_asm_input_bitfield_not_extracted.c`
(registered xfail against this report).

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-asm.c:asm_gen_code` prolog: the
operand load goes through `asm_operand_irop` / `tcc_gen_mach_load_to_reg`,
which keep only the container's btype from the SValue (`svalue_to_iroperand`
drops `VT_BITFIELD` / `BIT_POS` / `BIT_SIZE`), and no extraction (UBFX/SBFX)
is emitted after the load. `parse_asm_operands` extracts bit-fields with
`gv(RC_INT)` only for input operands, not for outputs, and `"+r"` is an
output. Missing condition: a non-memory `"+r"` (or input) bit-field operand
must be extracted after its prolog load, before the asm body.

## Regression lock
none

## Likely fix
In the prolog load loop, after emitting the load of a bit-field operand
(and after a `from_stack` pop), emit `ubfx`/`sbfx` (signedness from the
operand type) for the field into the destination register, using the
`BIT_POS`/`BIT_SIZE` from `op->vt->type.t`. 64-bit containers need a
lo/hi extraction. Keep memory (`"m"`) operands unextracted: they hand the
asm the object address.
