# source/backend/arch/arm/thumb/thop_customs_def.h

## `thop_call_custom`

- hash: 880fd360a6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial switch dispatch mapping a `THOP_CUSTOM_*` enum ID to the corresponding custom Thumb-2 encoder, returning `{size = 0}` on unknown ID.

**Needs.** None beyond the types.

**Checked by.** `thop_customs_def.h:41-111`.

**Tried.** Exercised in `out/t11_arm_init_hardfp_inline_none.c` (`26/70` lines), `out/t12_arm_init_hardfp_cfi.c` (`24/70`), `out/t20_restore_scratch_pop_saved1.c` (`22/70`), etc. (`same`).

**Open.** Nothing.
