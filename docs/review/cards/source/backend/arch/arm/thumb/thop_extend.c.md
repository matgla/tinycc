# source/backend/arch/arm/thumb/thop_extend.c

## `thop_extend`

- hash: 0951741134
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial table-driven helper forwarding extend encoding arguments (`ra = rm`, `imm = shift.value`) to `thop_emit_table`.

**Needs.** None beyond the types.

**Checked by.** `thop_extend.c:37-42`.

**Tried.** Exercised in `out/t6_postinc_widths.c`, `out/t14_decode_ldrsb_ldrsh_cache.c`, `out/t16_postinc_32_and_255.c`, `out/t21_movw_and_lda_stl.c` (`same`, 3/3 lines).

**Open.** Nothing.
