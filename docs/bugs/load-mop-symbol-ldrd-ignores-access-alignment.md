# tcc_gen_machine_load_mop reads a 64-bit symbol operand with LDRD without asking whether the access is 4-byte aligned

**Status:** open · **Severity:** correctness (miscompile / runtime fault: unaligned LDRD usage fault) · **Found:** 2026-12-04 (card of `tcc_gen_machine_load_mop`) · **Reported by:** claude-sonnet-5-5

## Summary

For a `MACH_OP_SYMBOL` source with `needs_deref` and a 64-bit destination, `tcc_gen_machine_load_mop` emits `LDRD` whenever
`sym_is_4_byte_aligned_for_64bit(sym, addend)` holds (arm-thumb-mem.c:200). That helper looks only at the *symbol*: addend a
multiple of 4, symbol not `packed`, not a struct, no explicit small alignment. A `char` array symbol passes it, because its
`VT_BTYPE` is not `VT_STRUCT`, although such an array can sit at any address (here `.bss+3`).
The two other 64-bit paths of the function (register-indirect, line 105, and LLOCAL, line 165) also require `src.align4 &&
!src.underalign_hint`, the frontend's proof about the *access*. The symbol path does not read either flag.

A packed-struct member read through a pointer that names a `char` array (`((struct PP *)bufa)->x`, member at offset 4) is
marked underaligned by the frontend. Once `symref_prop` has folded `T = &bufa + 4; *T` into the operand `GlobalSym+4***DEREF***`
(it keeps `aux`, so the underalign mark is still there), the symbol path ignores the mark and emits `ldrd r2, r3, [r1, #4]` with
`r1 = &bufa = .bss+3`: an unaligned LDRD, which faults on ARMv7-M/v8-M whatever UNALIGN_TRP says.
At `-O0` the pointer is a local variable, so the load is register-indirect, checks the hint, and uses two `ldr`.

## Reproducer

`out/sym_ldrd_packed_member.c`, judge verdict `hit`:

```c
#include <stdio.h>
struct __attribute__((packed)) PP { unsigned char c[4]; unsigned long long x; };
static unsigned char pad1[3];
static unsigned char bufa[40];
__attribute__((noinline)) unsigned long long s_a(int k) {
  struct PP *p = (struct PP *)bufa;
  unsigned long long r = p->x;
  return r + k;
}
int main(void) { pad1[0] = 1; for (int i = 0; i < 40; i++) bufa[i] = (unsigned char)(i * 5 + 1); printf("%llx\n", s_a(1)); return 0; }
```

Output:
- clang/gcc `-O2`, clang with ASan+UBSan: `38332e29241f1a16`
- tcc `-O0`: `38332e29241f1a16` (`adds r1, r2, #4; ldr r2, [r1]; ldr r3, [r1, #4]`)
- tcc `-O1`, `-O2`, `-Os`: no output, the program faults (`ldrd r2, r3, [r1, #4]`, `bufa` at `.bss+3`)
- tcc `-O1` with `TCC_DISABLE_PASS=symref_prop`: correct output (lines 199-206 of the function do not run)

(`bufa` is at `.bss+3` because `pad1` is 3 bytes of `.bss` in front of it; the same layout holds at every level.)

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-mem.c`, `tcc_gen_machine_load_mop`, `case MACH_OP_SYMBOL`, line 200:
`dest.is_64bit && dest_r1 != PREG_REG_NONE && sym_is_4_byte_aligned_for_64bit(sym, addend) && try_ldrd_pair(...)`.
Missing condition: the access itself must be proven 4-byte aligned (`src.align4 && !src.underalign_hint`), not only the symbol's declared type and the addend.
`sym_is_4_byte_aligned_for_64bit` (arm-thumb-emit.c:1219) also accepts any array symbol, whatever its element type; an
`unsigned char[]` or `short[]` has no 4-byte alignment.
`tcc_gen_machine_store_mop` has the same shape at line 503 (`sym_is_4_byte_aligned_for_64bit(sym, addend) && try_strd_pair`);
not judged here.

## Regression lock

None.

## Likely fix

Add `src.align4 && !src.underalign_hint &&` to the condition at line 200 (and the same on the store side); optionally let
`sym_is_4_byte_aligned_for_64bit` accept only arrays whose element type is at least 4 bytes wide.
A related, separate fault: a deref through a typedef `aligned(1)` / `aligned(2)` type (`typedef unsigned long long u64a1
__attribute__((aligned(1)))`, `*(const u64a1 *)(b + k)`) is read with LDRD at every level, -O0 included (`out/f1.c`, verdict `o0`: tcc -O0 faults at `k = 1`);
the cause is probably that `svalue_to_iroperand` (tccir_operand.c:723) takes `align4` from the base type's alignment
and the typedef's `aligned(1)` is not part of the type (not checked).

**Fix complexity:** S
