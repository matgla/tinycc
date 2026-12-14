# An inline asm memory operand naming a member of a local struct reads through a register nobody set

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second reading of `dce_dead_stackloc_stores`, a bystander) · **Reported by:** claude-opus-5-5

## Summary
`"m"(p.a)` with a local struct or union `p`: at -O1 and up the address of the operand is never put into the register the asm text names.
-O0 is right. Inline asm, -O1, -O2, -Os.

## Reproducer
```c
#include <stdio.h>
#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif
__attribute__((noinline)) int f(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  RD(r, p.a);
  return r;
}
int main(void) { printf("%d\n", f(3, 4)); return 0; }
```

Hosts and tcc -O0: `3`; tcc -O1, -O2, -Os: garbage (an address or what it holds). Code at -O1:
```
strd r0, r1, [sp]
ldr  r0, [r0, #0]       ; r0 is x, not &p.a;  -O0 has `add r0, sp, #16` before it
```
None of the 259 pass names in the sources (TCC_DISABLE_PASS) makes it right, so no single pass is at fault. Wider operands (`"m"(u.q)`, 64-bit): out/s2_asm4.c; `p.b`: out/s2_asm5.c.
An operand that is a plain scalar local (`"m"(q)`) is right (out/s2_asm3.c, g and h).

## Root cause
The front end saves the operand's SValue, `T2***DEREF***` with `T2 <-- Addr[StackLoc[-12]]`, and emits an ASM_INPUT marker for it. Propagation rewrites
the marker to `StackLoc[-12]` and T2's definition goes as dead (IR before and after the flat pipeline, `-dump-ir`). `source/ir/codegen.c`,
`tcc_ir_asm_inputs_from_ir`, line 1257 rebuilds an operand from its marker only when the constraint is none of `mQoV<>`: for a memory operand the saved SValue is used, with
the vreg T2 that has no register any more.

Missing condition: **the vreg in the saved SValue of a memory operand is still defined at the asm statement**.

## Regression lock
None.

## Likely fix
In `tcc_ir_asm_inputs_from_ir`, for a memory constraint whose saved value is a deref of a TEMP, take the address from the marker too when it names a frame slot (VT_LOCAL | VT_LVAL) or another
vreg; "+m" and "=m" outputs with `addr_read` need the same. Or mark such a TEMP as not to be propagated into an ASM_INPUT.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `tcc_ir_asm_inputs_from_ir` (`source/ir/codegen.c`) rebuilt an operand from its `ASM_INPUT` marker only
  when the constraint was none of `mQoV<>`. A memory constraint kept the front end's saved SValue — the deref of the
  address temp the propagation passes had deleted — so at -O1 and up the operand read through a register nobody set.
- Change: a memory-constraint input whose saved value names the object only through a TEMP follows its marker like
  every other input does. The new static helper `asm_input_memory_source` returns the object the marker names — a
  frame slot; a read through a live, unspilled register the address is in; or the one `LOAD`/`ASSIGN` that
  materialised the value out of a frame slot, whose source is the object — and declines when the marker knows only a
  value (a folded constant), still names the same temp, reaches no object, or the address is spilled. Saved values
  that already name their object directly (a frame slot, a VAR's home, a symbol) keep the saved SValue, and so do
  the output operands.
- Test: tests/ir_tests/1009_asm_memory_operand_struct_local.c — faults and prints nothing on the unfixed compiler at
  -O1, -O2 and -Os, passes at -O0/-O1/-O2/-Os on the fixed one (bench/basecheck.py). It holds the report's
  reproducer, `p.b`, both members in one asm statement, a member at a displacement, the low word of a 64-bit member,
  a union member, a member of a struct passed by value, a member read through a pointer to the member (also written
  through it), a constant-initialised struct, the `"+m"` form, and the shapes that were already right and must stay:
  a plain scalar local, a computed scalar, a local array element, a member also read by C afterwards.
- Code size: no function grew and none shrank; totals unchanged at every level (-O1 7292488 → 7292488, -O2 6217250 →
  6217250, -Os 6056480 → 6056480, `+0.000%`). IR suite 19818 passed / 201 skipped / 2 xfailed (both xfails already
  fail in the unchanged tree), golden IR ok, ASan+LSan suite 19743 passed / 265 skipped / 2 xfailed.
- Not covered: the same symptom in two shapes where no address is left to rebuild from, filed as
  docs/bugs/asm-memory-operand-read-forwarded-to-a-value.md (a member of a *nested* local struct, `"m"(p.in.b)`; a
  member read through a pointer to the local struct, `"m"(q->b)` — `ir_gen_deref_indexed_fusion` folds the marker's
  deref into an indexed load and `sl_forward`/`sra` then forward the stored value into it). The line above about
  `"+m"` and `"=m"` outputs is not needed: measured, an output operand of a local struct member already gets the
  member's address (`str r0, [r4]` with `r4 = &p.b`), and the wrong value the `"=m"` shape leaves behind is the
  `entry_store` defect already reported in docs/bugs/entry-store-ignores-asm-output-in-entry-block.md. An `"m"`
  operand naming a *global* symbol fails at the link, at -O0 included, for a different reason:
  docs/bugs/asm-memory-operand-global-symbol-out-of-pc12-range.md.

