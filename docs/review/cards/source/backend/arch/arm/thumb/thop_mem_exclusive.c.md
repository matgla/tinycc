# source/backend/arch/arm/thumb/thop_mem_exclusive.c

## `thop_exclusive`

- hash: abe097b3b9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial table-driven helper forwarding acquire/release load/store arguments (`rt`, `rn`) to `thop_emit_table`.

**Needs.** None beyond the types.

**Checked by.** `thop_mem_exclusive.c:31`.

**Tried.** Exercised in `out/t21_movw_and_lda_stl.c` (`same`, 2/2 lines).

**Open.** Nothing.
