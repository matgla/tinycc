# source/opt/flat/dce/trap_only_body_suppress.c

## `tcc_ir_opt_trap_only_body_suppress`

- hash: 407e474705
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Marks a non-naked `-O2` function `ir->noreturn = 1`, clears dirty register bitmaps and frame-pointer requests (with caller `regalloc.c:1260` resetting `loc = 0`), when the body contains nothing live except a single `TRAP`.

**Needs.**
1. Every live instruction in `[0, n-1]` is a single `TCCIR_OP_TRAP` (and the function is not `naked`), so control falls straight through `NOP`s from entry to `TRAP` and never returns.
2. No parameter, local frame slot, or callee-saved register setup is required before `TRAP`, and `codegen` handles `ir->noreturn = 1` + `loc = 0` + `leaffunc = 1` cleanly even for functions with stack/struct/variadic parameters.

**Checked by.**
1. `trap_only_body_suppress.c:26-49`.
2. `trap_only_body_suppress.c:53-56` (`ir_opt_reset_body_regs` sets `dirty_registers = 0`, `leaffunc = 1`; `codegen.c:7867-7870` skips epilogue when `ir->noreturn`).

**Tried.**  `out/p09_trap_and_nc.c` (variadic `trap_v` and by-value struct `trap_s` compiled cleanly at `-O2`/`-Os`; 20/24 lines covered, `same`).

**Open.**  Unlike `ir_opt_reset_elided_body_codegen_state`, this pass does not clear `parameters_live_intervals[p].allocation`; tested only via compile/link in `p09` (`TRAP` is abnormal termination, not executed in `main`).
