# source/opt/flat/scalar/self_copy.c

## `tcc_ir_opt_self_copy_elim_ex`

- hash: 989358cbba
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Opens the IR vreg index if not already open, runs `self_copy_gens` via `tcc_ir_opt_run_gens`, closes the vreg index if it opened it, and returns the change count.

**Needs.**
1. None beyond the types (`ctx` and `ctx->ir` non-NULL).

**Checked by.**
1. `tcc_ir_opt_self_copy_elim_ex:81-84` (`tcc_ir_vreg_index_open` / `close` handle `!ir` and nested open state safely).

**Tried.**
- Trivial (5/5 lines covered in all runs, e.g. `out/t01_vt_store.c`).

**Open.**
- Nothing.
