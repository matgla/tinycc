# deref_indexed takes `*(int *)8` for the offset 8

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second reading of the card of `di_try`) · **Reported by:** claude-opus-5-5

## Summary

A read of a constant address is the operand `#8***DEREF***`: an IMM32 with `is_lval`. `ssa:deref_indexed`, and the flat
`deref_indexed_fusion` before it, look only at the tag. `p + *(int *)8` becomes `[p, #8]`: the read is gone and its address is the
offset. Wrong code at -O1, -O2 and -Os, for addresses 0..4095 (on ARMv8-M the vector table). A volatile read is lost too.

## Reproducer

```c
#include <stdio.h>
#define N __attribute__((noinline))
int a[4] = {1, 2, 3, 4};
struct K { char *p; };
N int f(struct K *k, int v) { char *p = k->p; char *q = p + *(int *)8; return v ^ *(int *)q; }
int main(void) { int off = *(volatile int *)8; struct K k = {(char *)((unsigned)a - off)}; printf("%d\n", f(&k, 5)); return 0; }
```

On QEMU (mps2-an505): `4` at -O0; a bus fault at -O1, -O2 and -Os; `4` at -O2 with `TCC_DISABLE_PASS=ssa:deref_indexed`.

The flat pass: `N int f(char *p, int v) { return v ^ *(int *)(p + *(int *)8); }`, called with the same pointer, is `4` at -O0 and
faults at -O1, -O2 and -Os. In a program with that function, disabling `ssa:deref_indexed` did not help. The code at -O2, also with
`*(volatile int *)8`:

```
ldr   r2, [r0, #8]
eor.w r0, r1, r2
bx    lr
```

The program reads an absolute address, so clang with the sanitizers cannot run it on the host. The oracle is tcc -O0 on QEMU.

## Root cause

```
before                              after ssa:deref_indexed
0002: T4 <-- T3 ADD #8***DEREF***   0002: T5 <-- T3 LOAD_INDEXED #8
0004: T2 <-- P1 XOR T4***DEREF***   0004: T2 <-- P1 XOR T5
```

- `source/opt/ssa/memory/deref_indexed.c`, `di_try` (176): `a2.tag == IROP_TAG_IMM32` without `!a2.is_lval`. The shift amount (160)
  has the same gap: `i << *(int *)ADDR` is `SHL #ADDR***DEREF***`. Only addresses 1..3 pass the test of the scale; no program was made.
- `source/opt/flat/fusion/gens_fusion.c`, `ir_gen_deref_indexed_fusion`, the displacement branch: `irop_get_tag(add_src2) ==
  IROP_TAG_IMM32` and the mirrored test of `add_src1`. In the dump the change is between `const_call_replace` and
  `compact_nops_pre_slfwd`.

Missing condition: **the constant operand is a value, not a read of memory at that address**.

## Regression lock

None.

## Likely fix

Require `!is_lval` on the immediate at these places. The load and store displacement fusions next to them
(`function_pipeline.c`, 87-93) were not checked for the same gap.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: di_try in opt/ssa/memory/deref_indexed.c and ir_gen_deref_indexed_fusion in opt/flat/fusion/gens_fusion.c only need !is_lval on the IMM32 displacement and shift-amount operands.)
