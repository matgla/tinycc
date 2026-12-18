# source/backend/arch/arm/thumb/thop_alu_reg.c

## `thop_alu_reg`

- hash: 7b007bbe19
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial table-driven helper forwarding 3-register ALU encoding arguments to `thop_emit_table`.

**Needs.** None beyond the types.

**Checked by.** `thop_alu_reg.c:43`.

**Tried.** Exercised across `out/t3_asm_all_kinds.c`, `out/t6_postinc_widths.c`, etc. (`same`, 2/2 lines).

**Open.** Nothing.
