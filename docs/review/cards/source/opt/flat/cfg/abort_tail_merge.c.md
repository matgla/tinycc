# source/opt/flat/cfg/abort_tail_merge.c

## `tcc_ir_opt_abort_tail_merge`

- hash: fa3eaffe81
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  When multiple guarded zero-arg `noreturn` call sites share a callee, it keeps one site inline as a sink and rewrites the others to jump to the sink on the inverted condition, redirecting any jumps targeting their entries to the sink and NOPing their call sequences.

**Needs.**

1. No un-enumerable control flow (`IJUMP`, `SWITCH_TABLE`, `SWITCH_LOAD`) can enter a NOPed call sequence or depend on an entry's `is_jump_target`.
2. Every merged site targets the exact same `noreturn`, zero-arg `callee` (`cal[t] == callee`), so jumping to `sink` instead of `entry` is equivalent.
3. `invert_condition(cond)` is the exact logical complement of `cond` on the CPSR flags live at `JUMPIF` (signed, unsigned, and `FCMP`/NaN compares).
4. Every `JUMP` and `JUMPIF` targeting a redirected site's `entry` (`i + 1`) is redirected to `sink` before `i + 1 .. j` is NOPed, and `entry`'s `is_jump_target` is cleared only when no edge still targets `entry`.
5. `sink` is preserved intact (never NOPed) and marked `is_jump_target = 1` whenever at least one site redirects to it.
6. Multiple rewrites in one pass do not interfere: guard intervals `[i, j]` are disjoint, `sink` is fixed per callee, and a redirected `entry` cannot be `CONT` of another guard site.
7. Flags live at `JUMPIF` remain unchanged for `JUMPIF !cond -> sink` and on fall-through to `CONT` (`j + 1`).

**Checked by.**

1. Line 117 (`ir_opt_fn_features(ir) & (IR_FN_IJUMP | IR_FN_SWITCH_TABLE | IR_FN_SWITCH_LOAD)`); `opt_generation` is 0 outside the flat engine so `ir_opt_fn_features` (`source/opt/util/block_scan.c`:52-59) always rescans.
2. `ir_abort_guard_site` enforces `noreturn` and `argc == 0`; lines 135, 164 match `cal[t] == callee`; lines 142-143, 169-170 skip callees past `MAX_SINKS` (8).
3. Lines 176-178 skip if `invert_condition(cond) < 0`. `source/opt/util/cond_util.c`:206-233 computes `cond ^ 1`, which in `mapcc` (`source/backend/arch/arm/thumb/arm-thumb-gen.c`:3239-3274) is the exact bitwise complement of each ARM CPSR condition test.
4. Lines 181-197 redirect `JUMP`/`JUMPIF` targeting `entry` to `sink` and clear `is_jump_target` when `ir->compact_instructions[entry].is_jump_target` is set; `asm goto` on `entry` is rejected by `ir_abort_guard_site`:75; `IJUMP`/`SWITCH_*` by line 117. Relies on prior passes having `is_jump_target` set on `entry` whenever a `JUMP`/`JUMPIF` targets `entry`: NOTHING checks `is_jump_target == 0` against `JUMP`/`JUMPIF` targets.
5. Lines 173-174 skip `entry == sink`; lines 218-223 set `ir->compact_instructions[sink].is_jump_target = 1` after the scan when `sink_used[s]` is set.
6. Disjointness follows from `ir_abort_guard_site` (`JUMPIF` at `i`, `FUNCCALL*` at `j >= i + 1`); a guard site's `CONT` (`j' + 1`) follows `FUNCCALL*`, so it cannot equal `entry` (`i + 1`, which follows `JUMPIF`).
7. `JUMPIF` (`source/ir/codegen.c`:7086-7133) and `NOP` do not modify flags; `sink` never returns.

**Tried.**

- 1-7: `out/atm_or_redirect.c` (74/78 lines ran, covering lines 181-196 `is_jump_target` redirect and `MAX_SINKS > 8` skip at 143, 170) and `out/atm_cover_more.c` (74/78 lines ran, covering `n < 3` at 114 and `SWITCH_TABLE` at 118, plus `goto L_abort` redirect when `L_abort` is not the sink), `out/atm_nan_hard.c` (`// float-abi: hard`): all `same`. (76/78 lines covered across the suite; unreached: 110 env var `TCC_NO_ABORT_MERGE`, 178 `invert_condition < 0`.)

**Open.**  Lines 110 (`TCC_NO_ABORT_MERGE`) and 178 (`invert_condition < 0`, e.g. `TOK_Nset`/`TOK_Nclear` if ever emitted on `JUMPIF`) were not reached.

## `ir_abort_guard_site`

- hash: f6ccb555c2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  When it returns `>= 0` (`i + 1`): instructions `[i .. call_idx]` form `JUMPIF cond -> j + 1; FUNCPARAMVOID*; FUNCCALL{VOID,VAL} noreturn (argc == 0)` with no interior jump target (`i + 2 .. j`) and no `asm goto` entering `i + 1 .. j`.

Its caller `tcc_ir_opt_abort_tail_merge` treats a non-negative return as proof that `i` may be inverted to another `callee` sink and `i + 1 .. j` replaced by `NOP`s. Returning `-1` is always safe.

**Needs.**

1. `i + 1 < n`, `jif` at `i` is `TCCIR_OP_JUMPIF` with `IMM32` target `cont` and condition `cond`.
2. Any `TCCIR_OP_FUNCPARAMVOID` instructions in `i + 1 .. j - 1` have no runtime effect and need no argument setup.
3. `call` at `j < n` is a direct `FUNCCALLVOID` or `FUNCCALLVAL` to a `noreturn` function (`callee`) with 0 arguments (no register, stack, `sret`, or static-chain setup before `i + 1`), and any `FUNCCALLVAL` dest is dead.
4. `cont == j + 1` (the `JUMPIF` skips only `i + 1 .. j` and nothing beyond `j`).
5. No control-flow edge (`JUMP`, `JUMPIF`, `IJUMP`, `SWITCH_TABLE`, `SWITCH_LOAD`, `asm goto`) enters `i + 2 .. j`, and no un-redirectable edge (`IJUMP`, `SWITCH_TABLE`, `SWITCH_LOAD`, `asm goto`) enters `i + 1`.
6. `is_zero` only hints sink preference for `cbz`/`cbnz` preservation and cannot affect correctness.

**Checked by.**

1. Caller `tcc_ir_opt_abort_tail_merge` loops `i + 1 < n` (129, 157); line 45 checks `jif->op == TCCIR_OP_JUMPIF`; lines 48-49 read `cont`/`cond`.
2. `source/backend/arch/arm/thumb/arm-thumb-call.c`: `tcc_gen_machine_func_parameter_mop` returns immediately for `TCCIR_OP_FUNCPARAMVOID` (5925-5926) without emitting code or modifying argument state (`irexec.c`:2282 no-op).
3. Lines 59-60 (`FUNCCALLVOID`/`FUNCCALLVAL`), 63-65 (`tcc_ir_callee_is_noreturn(callee)` in `source/opt/flat/dce/dce.c`:24-39), 66-67 (`TCCIR_DECODE_CALL_ARGC == 0`). An indirect call yields `callee == NULL` (`tcc_ir_callee_is_noreturn` returns 0). Hidden `sret` (`FUNCPARAMVAL`) or static chain (`SET_CHAIN`) sits before `call` at `i + 1 .. j - 1` and fails line 59 (or `argc != 0` at line 66). `FUNCCALLVAL` dest is dead because `callee` never returns.
4. Line 68-69 (`if (cont != j + 1) return -1;`).
5. `i + 2 .. j`: lines 71-73 check `is_jump_target`, which relies on prior passes keeping `is_jump_target` set on every target of `JUMP`/`JUMPIF`: NOTHING in this function verifies `is_jump_target` against a scan of `JUMP`/`JUMPIF`. `asm goto` on `i + 1 .. j`: lines 75-76 (`ir_abort_seq_has_asm_goto_target`). `IJUMP`/`SWITCH_TABLE`/`SWITCH_LOAD`: caller `tcc_ir_opt_abort_tail_merge` line 117 (`ir_opt_fn_features`).
6. Lines 79-91; caller uses `zero_entry` only at line 172 to pick among valid sites.

**Tried.**

- 5: `out/atm_basic.c`, `out/atm_or_redirect.c`, `out/atm_edge_cases.c`, `out/atm_asm_goto.c`, `out/atm_asm_goto_inline.c`, `out/atm_cover_more.c` (36/41 lines ran in `atm_edge_cases.c` and `atm_cover_more.c`, plus line 76 in `atm_asm_goto.c`; unreached: 55, 65-69, 73): all `same`.
- 3, 6: `out/atm_nan_hard.c` (`// float-abi: hard` with `float`/`double` NaN compares), `out/atm_nan_vla_soft.c` (soft-float `double` NaN + `setjmp` + VLA), and `out/atm_cover_more.c` (`asm goto` with `"+r"` output): all `same`.

**Open.**  Lines 67 (`argc != 0` after `FUNCPARAMVOID*`), 69 (`cont != j + 1`), and 73 (`is_jump_target` inside `i + 2 .. j`) were not triggered because C calls with args emit `FUNCPARAMVAL` at `i + 1` and `noreturn` arms have no reachable code before `CONT`.

## `ir_abort_seq_has_asm_goto_target`

- hash: f36b7b2d1a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  When it returns 0: no `INLINE_ASM` in `ir` has an `asm goto` label landing in `[i + 1, j]`.

Its caller `ir_abort_guard_site` relies on 0 to allow `tcc_ir_opt_abort_tail_merge` to NOP `i + 1 .. j`; returning 1 is always safe.

**Needs.**

1. `ir->func_has_asm_goto` is non-zero whenever any `TCCIR_OP_INLINE_ASM` in `ir` has `asm goto` targets.
2. Every `asm goto` label of an `INLINE_ASM` is enumerated consecutively from `k = 0` without a `-1` gap before a valid label.
3. `tcc_ir_asm_goto_target(ir, q, k)` resolves each label's current instruction index accurately after prior passes.

**Checked by.**

1. `source/ir/gen/asm.c`: `tcc_ir_asm_add` sets `ir->func_has_asm_goto = 1` when `nb_labels > 0` (57-58). (If an inline function containing `asm goto` is expanded, `inline/analysis.c` / frontend still lowers via `tcc_ir_asm_add`.)
2. `source/ir/gen/asm.c`: `tcc_ir_asm_goto_target` (122-137) walks `0 .. ia->nb_labels - 1` via `tcc_ir_label_insn`. Relies on every `asm goto` label in `ia` being noted (`tcc_ir_label_note`); an unnoted label `k` would return `-1` and stop the `for` loop at line 32 early: NOTHING in the loop guards against a `-1` hole, though C requires all `asm goto` labels in a function to be defined.
3. `source/ir/frame.c`: `tcc_ir_label_insn` / `label_resolve` (327-345) resolves by `orig_index == l[2]` or cached `l[1]`, maintained by `tcc_ir_label_sync` (349-353) before compaction.

**Tried.**

- 1, 2, 3: `out/atm_asm_goto.c`, `out/atm_asm_goto_inline.c`, `out/atm_cover_more.c` (with `asm goto` targeting `L1` at `i + 1`, multiple labels `L1, L2`, `asm goto` inside `static inline`, and `asm goto` with `"+r"` output): all `same`, 12/12 lines covered across `atm_basic.c` + `atm_cover_more.c`.

**Open.**  Nothing.
