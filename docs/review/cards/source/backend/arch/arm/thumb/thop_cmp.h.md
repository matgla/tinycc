# source/backend/arch/arm/thumb/thop_cmp.h

## `th_cmp_imm_handler`

- hash: 8f75bdfad3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial adapter matching `thumb_imm_handler_t` that ignores `rd` and forwards to `th_cmp_imm(rn, imm, flags, enc)`.

**Needs.** None beyond the types.

**Checked by.** `thop_cmp.h:37-38`.

**Tried.** Exercised in `out/t5_postinc_load_spill_pressure.c`, `out/t13_restore_scratch_no_fp_pic.c`, `out/t22_postinc_store_same_reg_live.c`, etc. (`same`, 2/2 lines).

**Open.** Nothing.
