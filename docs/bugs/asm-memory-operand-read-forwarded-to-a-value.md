# An inline asm memory operand whose read a value-forwarding pass replaced with a value still loses its address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (measuring the reach of the fix for `asm-memory-operand-loses-its-address.md`) · **Reported by:** qwen3.8-flash-next-iq3_xxs

## Summary

The sibling shapes of `asm-memory-operand-loses-its-address.md` where the member's address is built with an
arithmetic step — a member of a **nested** local struct (`"m"(p.in.b)`) or a member read through a **pointer to the
local struct** (`"m"(q->b)`) — are still wrong at -O1, -O2 and -Os. Same symptom (the operand reads through a
register nobody set), different mechanism: here the `ASM_INPUT` marker is not rewritten to another name for the same
object, it is rewritten to the object's **value**, and no address survives to rebuild the operand from.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int h(int x, int y)
{
  struct outer { int z; struct { int a, b; } in; } p = { x, { y, y + 1 } };
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(p.in.b));
  return r;
}
struct pair { int a, b; };
__attribute__((noinline)) int e(int x, int y)
{
  struct pair p = { x, y };
  struct pair *q = &p;
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(q->b));
  return r + p.a;
}
int main(void) { printf("%d %d\n", h(1, 5), e(3, 4)); return 0; }
```

| level | output | expected (`h` reads `p.in.b` = 6; `e` = 4 + 3) |
|---|---|---|
| host gcc, tcc -O0 | `6 7` | |
| tcc -O1, -O2, -Os | `756023297 110979` | `6 7` |

No single `TCC_DISABLE_PASS` name mends it (`sra`, `compact_nops_pre_slfwd`, `sl_forward`, `ZZ_csfwd` each leave the
other function wrong).

## Root cause

`h`, IR before the flat pipeline (`T5` is `&p + 8`, the member's address):

```
0009: T3 <-- Addr[StackLoc[-16]]
0011: T5 <-- T3 ADD #8
0012: VReg? <-- T5***DEREF***      the "m" operand's marker
```

`ir_gen_deref_indexed_fusion` (`source/opt/flat/fusion/gens_fusion.c:583`, the `deref_indexed_fusion` gen run from
`run_opt_pipeline` as `fusion_deref_indexed_gens`) folds the deref into an indexed load and rewrites the marker to
that load's result:

```
0011: T7 <-- T3 LOAD_INDEXED #8
0012: VReg? <-- T7
```

Then `sl_forward` (`source/opt/engine/pipeline_table.c:159`, `opt_store_load_fwd`) or `tcc_ir_opt_sra`
(`source/opt/flat/memory/sra.c:3283`, called from `source/ir/regalloc_entry.c:2904`) replace the load with the value
the slot holds (`T7 <-- T1 [ASSIGN]`, `T1 = y`).
`e` takes the same path one step earlier: `T3***DEREF***` with `T3 = q + 4` becomes `T6 <-- T2 LOAD_INDEXED #4`,
then `T6 <-- T1 [ASSIGN]`.

At codegen the marker names a plain value vreg, so `tcc_ir_asm_inputs_from_ir` (`source/ir/codegen.c`) declines to
rebuild the operand from it and lowers the saved SValue instead — a deref of the address temp the passes deleted —
and `ldr r0, [r0]` reads through the register holding `y`.

Missing condition: **an `ASM_INPUT` / `ASM_OUTPUT` marker consumes the OBJECT, not a value: a fold may replace its
lvalue operand only with another name for the same object.** `ir_gen_deref_indexed_fusion` already refuses the fold
for a consumer that needs an address — "A STRUCT lvalue (a by-value PARAM) means 'the struct at this address': its
address must reach the consumer, and no single load yields it" (line 634) — but it only excludes LOAD/STORE/ASSIGN/
branch/call/return opcodes as consumers, not the two asm marker ops (`IR_HZ_ASM` in `source/ir/op_props.h` marks the
marker a hazard for *other* transforms; nothing marks its operand as non-replaceable).

## Regression lock

None. tests/ir_tests/1009_asm_memory_operand_struct_local.c covers the forms the codegen fix does handle
(`p.a`, `p.b`, both at once, a member at a displacement, the low word of a 64-bit member, a union member, a
by-value struct parameter, a member read through a pointer to a member); these two shapes are not in it because they
are still wrong.

## Likely fix

In `ir_gen_deref_indexed_fusion`, skip a consumer whose op is `TCCIR_OP_ASM_INPUT` or `TCCIR_OP_ASM_OUTPUT`, next to
the STRUCT-lvalue guard that is already there. `sl_forward`/`sra` then have no materialised load to forward and the
address reaches codegen, where the rebuild in `tcc_ir_asm_inputs_from_ir` turns it into the direct slot access.
Alternative: have the front end mark such a TEMP as non-propagatable, as `asm-memory-operand-loses-its-address.md`
suggests.


**Fix complexity:** M
