## `tcc_ir_gen_return_value`

- hash: 256f5a26f4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Trivial forwarding wrapper: emits a `TCCIR_OP_RETURNVALUE` instruction for `val` via `tcc_ir_put`.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  `out/union_arr_sub_cse.c` (`hit` in another function; 3 of 3 lines ran); `out/param_align16_sret.c` (`same`, 3 of 3 lines ran).

**Open.**  none
