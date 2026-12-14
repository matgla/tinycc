# The inline-asm prolog parks a permuted input on the stack as raw halfwords outside ot(): the register-content caches keep believing the popped register holds what an earlier operand load left there

**Status:** open · **Severity:** correctness (miscompile, unconfirmed: found by reading, no reproducer) · **Found:** 2026-12-14 (reading `asm_gen_code` while fixing the output-store ordering) · **Reported by:** qwen3.8-flash-next

## Summary

`asm_gen_code`'s prolog sequences the operand loads as a parallel move.  When they
form a permutation cycle it parks one source on the stack and pops it into its
destination later:

```c
gen_le16(0xe92d); /* STMDB SP!, {src, lr} */   /* arm-thumb-asm.c:612 */
...
gen_le16(0xe8bd); /* LDMIA SP!, {dst, lr} */   /* arm-thumb-asm.c:574 */
```

Those two halfwords go straight into the section.  Nothing else in the prolog
bypasses `ot()`: every operand load is `tcc_gen_mach_load_to_reg`, which reaches
`ot_check_mov_reg` / `load_from_base`, and `ot()` maintains the register-content
caches (`mov_equiv[]`, `imm_cache[]`, the str/ldr cache).  The pop writes
`dst` and `lr` with none of that seeing it.  A load the same prolog emits after
the pop — one the parked node's cycle unblocks — is then decided against a stale
state: `ot_check_mov_reg` drops it as a copy between registers `mov_equiv` still
believes equal, or a later constant materialization is skipped because
`imm_cache[dst]` still claims `dst` holds that value.

The epilog's park (added with the output-store ordering fix) emits its pair
through `ot_check(th_push(...))` / `ot_check(th_pop(...))` for exactly this
reason: `ot()` treats a block transfer as an unclassified opcode and resets the
caches, which is what a pop into a live register needs.

## Reproducer

none found.  It needs two permutation cycles among the input loads (so one cycle
is popped while another is still being emitted) and a load whose source and
destination the stale equivalence class makes equal.  A single cycle pops last,
and the epilog resets the caches after the asm body, so the window is only the
rest of that prolog.

## Root cause

source/backend/arch/arm/thumb/arm-thumb-asm.c, `asm_gen_code`, prolog: the
`from_stack` branch emits `gen_le16(0xe8bd)` and the cycle-breaking branch emits
`gen_le16(0xe92d)`.  Missing check: the pop writes registers, so it must reach
`ot()` (or at least invalidate `dst` and `R_LR` in `mov_equiv`, `imm_cache` and
the str/ldr cache) the way the epilog's park now does.

Not a defect, noted so the next reader does not chase it: the parked 8 bytes are
also outside `asm_save_sp_bias`, but no frame-relative access is computed while a
value is parked — a round with nothing emittable contains only register-to-
register moves, since a load that reads memory or an immediate is never blocked
by anything and is emitted before the first park.

The same shape exists at the epilog's register restore (`gen_le16(0xe8bd);
gen_le16(saved_regset)`), which also writes registers outside `ot()` after the
output stores filled the caches; whether a store can leave an entry for one of
the restored registers was not checked here.

## Regression lock

none

## Likely fix

Emit the park pair through `ot_check(th_push((1u << src) | (1u << R_LR)))` and
`ot_check(th_pop((1u << dst) | (1u << R_LR)))`, as the epilog does; the encoders
cover r0-r12 plus lr (PUSH/POP T1 when the list fits the 16-bit form, T2
otherwise), so the same instructions come out and the caches see the write.
