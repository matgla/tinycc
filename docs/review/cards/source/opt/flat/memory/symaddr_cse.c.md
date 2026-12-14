# source/opt/flat/memory/symaddr_cse.c

## `symaddr_count`

- hash: 5368e74712
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For a SYMREF operand, bumps (or creates) the (sym, addend) entry as address-value use (`count`) or as `[sym]` access (`lval_count`, `has_lval`); returns 0 for anything else, including symbols of pair type.

**Needs.**
1. A non-lval SYMREF operand is an address value, constant for the whole function (so that the hoisted copy equals it at every use).
2. `is_lval` on the operand really separates "value of symbol" from "address of symbol" (a `[sym]` read must set `has_lval`, which blocks EARLY selection).
3. Symbols that cannot be copied into an INT32 vreg through a plain ASSIGN are excluded (pair types), and the type read is the symbol's, not the operand's.
4. (sym, addend) identifies the address: two entries never share an address, one entry never covers two.

**Checked by.**
1. NOTHING for "constant" (no check of symbol kind: TLS, weak, label, string literal, function, scalar `__thread`). `is_lval` of the operand: line 66.
2. lines 45, 66, 71-72.
3. lines 57-60 (`VT_COMPLEX`, `VT_DOUBLE`, `VT_LLONG`, `VT_LDOUBLE`, read from `sr->sym->type`, line 57). `VT_FLOAT`, structs and arrays of pair types pass (an array's btype is VT_PTR): NOTHING forbids hoisting `double d[8]; d + n`; it is hoisted and that is harmless for an address value.
4. line 64.

**Tried.** (1): out/p2_tls.c (`__thread` array, three `g + n`), out/p7_types.c (short, unsigned/signed char, bool, float, struct, void*, int**, scalar through `(signed char *)&x`, string literal `"abcde" + n`), out/p17_label.c (`&&L0 + n` three times, computed goto back to the label): all "same". (3): out/p15_pair.c — `double d[8]; d + n` and `long long l[8]; l + n` are hoisted (T <- GlobalSym), output "same"; scalar pair-typed globals only ever appear as lval, so line 60 did not run.

**Open.** Scalar `double`/`long long`/`_Complex` globals as `&x + n`: not produced by a program (line 60 unexercised). A scalar pair global passed by address is expected to be refused by lines 57-60; not shown.

## `symaddr_collect`

- hash: 0eac2d4a46
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Walks every instruction and counts SYMREF operands of ADD (src1, src2) and of LOAD, STORE, ASSIGN, FUNCPARAMVAL, LOAD_INDEXED, STORE_INDEXED, CMP (dest where has_dest, src1 where has_src1, src2 only for CMP).

**Needs.**
1. Every op a generator rewrites has its relevant operands counted here (a rewrite may only fire on an operand `symaddr_count` has seen, otherwise an entry could be selected while a lval use of the same address goes unnoticed).
2. The iteration covers the whole array (`next_instruction_index`).
3. The src2 restriction to CMP does not skip an operand that carries a symbol.

**Checked by.**
1. ADD: line 88-90 (both sources). STORE's address is its `dest`: lines 99-100. ASSIGN/FUNCPARAMVAL src1: 102-103. CMP src2: 105-106. LOAD_INDEXED/STORE_INDEXED: their base is src1/dest, counted through 99-103; the index (src2) is never a symbol. Lines 94-97 versus the generator table (`symaddr_cse_gens`: ADD, STORE, LOAD, LOAD_INDEXED, STORE_INDEXED, ASSIGN, FUNCPARAMVAL, CMP): same set.
2. line 86.
3. NOTHING — for non-CMP ops src2 is not looked at; in the ops listed src2 is an index/scale/condition, never a SYMREF. By the IR shapes in the dumps.

**Tried.** (3): out/p15_pair.c (CMP of pointers, INDEXED loads/stores) and out/p9_vla.c: "same".

**Open.** Line 101, 104, 107 (dest/src1/src2 of the remaining ops holding a symbol) never ran: no program made a LOAD dest or CMP src2 a SYMREF.

## `symaddr_sort`

- hash: ecb3aff7ef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Orders entries by `count + lval_count`, descending (exchange sort).

**Needs.** none beyond the types (only the order of hoisting depends on it; correctness does not).

**Checked by.** NOTHING (not needed: selection is per entry, order only decides who fits under the limit).

**Tried.** out/p11_pressure.c (17 candidate symbols, limit below 16): "same".

**Open.** nothing.

## `symaddr_select`

- hash: f36499cf10
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  Sorts the entries, then picks up to `limit` (hoist budget, 2..16) of them: EARLY only address-value-only entries with `count >= 3`; LATE anything with `count + lval_count >= 2`. Allocates the hoist vreg of each and returns how many.

**Needs.**
1. EARLY: a selected entry has no lval use at the same (sym, addend) — the ADD/STORE rewrites must not hide a `[sym]` access from the folds that follow.
2. EARLY: at least three real address uses, so the hoist is not a loss.
3. The vreg allocated is new and never used elsewhere (the hoisted def is its only def).
4. An entry left unselected is marked so (selected = 0): `symaddr_find_exact`/`symaddr_find_base` test `selected` before using `hoist_vreg`.
5. `limit >= 1` whenever something is selected, and `num_hoist` equals the number of inserted defs (index of the first original instruction).

**Checked by.**
1. line 147 (`entries[i].has_lval`), fed by symaddr_count lines 66-72.
2. line 147 (`count < 3`).
3. line 149 (`tcc_ir_vreg_alloc_temp`); vreg.c: tcc_ir_vreg_alloc_temp.
4. line 152; `SymaddrEntry entry = {0}` at line 75.
5. lines 131-132 (`limit < 2 -> 2`), loop condition line 136; symaddr_insert_defs counts the same `selected` entries.

**Tried.** out/p5_store_static.c and out/p13_hidden_write.c: a `g[1] = v` store at addend 0 beside three `g + n` uses — entry (g,0) has `has_lval`, not selected ("not: 132-134, 149-154" in p13 when all uses share the addend). out/p8_store2.c: uses at `g + 100`, stores at other addends — selected, stores rewritten, "same".

**Open.** `tcc_ir_vreg_alloc_temp` returning -1 (line 151) and the budget exceeding 16 (line 134) were never reached.

## `symaddr_insert_defs`

- hash: 039c469e97
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  For each selected entry inserts `T <- sym+addend` (ASSIGN, INT32 vreg, fresh SYMREF pool entry with flags 0) at index 0, 1, ... of the function.

**Needs.**
1. The inserted ASSIGN materialises the same address the original operand did: same sym, same addend; nothing else of the original operand mattered (flags, aux, btype).
2. Index slot is before every original instruction, so the def dominates all uses, including those in loops and behind labels.
3. The shift is reflected in every jump target, switch-table target and label position.
4. The def is complete by itself (operands laid out as ASSIGN expects, pool slots contiguous).

**Checked by.**
1. lines 166-167: sym and addend copied from the entry, which symaddr_count copied from the original (`sr->sym`, `sr->addend`). Flags: NOTHING (pool flags LVAL/LOCAL are dropped; fine for a non-lval global, a `selected` entry is never a local since locals are STACKOFF/vreg). Aux: NOTHING.
2. line 161 (`slot = 0`), line 173 (before `slot`), line 175.
3. ir_insert.c: gsym_cse_insert_before (patches JUMP/JUMPIF, switch tables, frame scopes, `label_pos`).
4. lines 169-172.

**Tried.** (1): out/p1_addend.c — addend 5 and 70000 on a 100000-byte array, "same" (ASSIGN `T <- GlobalSym+70000`); out/p2_tls.c, out/p17_label.c, out/p7_types.c as for symaddr_count. (2)+(3): out/p16_entry0.c (loop head and switch at the top of the function), out/p6_loop0.c, out/p17_label.c (computed goto back to the first block), out/p14_asmgoto.c (`asm goto`): all "same".

**Open.** What codegen does with the dropped `aux` bits of a non-lval SYMREF source of ADD (none were visible in the dumps of these programs).

## `symaddr_find_exact`

- hash: 0531a810a1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the selected entry with the same sym and addend as a non-lval SYMREF operand, else NULL.

**Needs.**
1. Only non-lval SYMREF operands match (an lval operand is a read of the symbol, not its address).
2. Match is on both sym and addend (the replacement vreg carries no addend).
3. Only selected entries (others have no valid `hoist_vreg`).

**Checked by.** 1. line 183. 2. line 190. 3. line 190.

**Tried.** none needed.

**Open.** line 184 (lval SYMREF reaching it) and 187 (NULL sym) did not run.

## `symaddr_entry_end`

- hash: 2460c075b6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  Index of the first jump-target or control-flow instruction after the hoisted block (EARLY only lets symaddr_store rewrite from there on).

**Needs.** none beyond the types: the hoisted def dominates the whole function, so the bound is a policy limit, not a correctness one (wrong either way only changes how many stores are rewritten).

**Checked by.** NOTHING (hidden entries before the first listed jump — a label reached by `goto *p` — are not seen, but that only makes the EARLY store rewrite apply to more stores than intended; each is still dominated by the def).

**Tried.** out/p17_label.c (computed goto into the first block, `is_jump_target` at index 2 and IJUMP): "same".

**Open.** nothing.

## `symaddr_add`

- hash: b24c7e34d4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  `V <- sym+addend ADD x` becomes `V <- T ADD x` with the hoisted vreg T (src1, else src2); runs in EARLY and LATE.

**Needs.**
1. The replaced operand is an address value, not a `[sym]` read (else the ADD would add the loaded value).
2. T holds exactly `sym+addend` at this instruction.
3. The new INT32 vreg operand is a valid source for this ADD (the old operand's btype/signedness did not change what the ADD computes).
4. The instruction is after the hoisted defs (T defined).

**Checked by.**
1. symaddr_find_exact line 183 (`op.is_lval` rejected).
2. symaddr_find_exact line 190 (same sym and addend); symaddr_insert_defs line 166-167.
3. NOTHING — btype forced to IROP_BTYPE_INT32 at lines 218/221.
4. NOTHING in this function (no `i >= st->num_hoist`); guaranteed by symaddr_insert_defs (defs at index < num_hoist) and the gens scan order.

**Tried.** (3): out/p7_types.c — pointee short, unsigned char, signed char, bool, float, struct, void*, int**, string literal; out/p14_asmgoto.c — `(long long)n` as index (`(signed char *)g + (long long)n`); out/p1_addend.c: all "same". Only src1 was ever replaced (lines 219-221 did not run: the frontend puts the symbol first).

**Open.** A symref in src2 (`n + g` keeps the symbol first in the IR) has no program. An ADD with a symbol on both sides rewrites src1 and returns (src2 left): missed optimisation, not a miscompile.

## `symaddr_find_base`

- hash: af8d0eb45b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns a selected entry of the same symbol whose addend differs from the operand's by an encodable delta (-255..4095), with the delta in `*out_delta`.

**Needs.**
1. Same symbol object (delta is the only difference).
2. Delta computed without overflow/truncation in 64 bits, and in the range the later STORE_INDEXED/LOAD_INDEXED immediate can encode.
3. Selected only.

**Checked by.** 1. line 230. 2. line 232 (`int64_t`), line 233. 3. line 230.

**Tried.** out/p8_store2.c — base at +400 bytes, stores at deltas -240, +16, +240, +244; one at -400 declined: "same".

**Open.** The range check is in this predicate, but which operand slot (the index, src2) receives the delta is left to each rewrite; the immediate encoding of STORE_INDEXED/LOAD_INDEXED for -255 is not checked here.

## `symaddr_store`

- hash: f0b0e768f2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  `STORE [sym+addend] <- v` becomes `STORE_INDEXED [T, #delta] <- v` where T is a hoisted address of the same symbol (EARLY: only at or after `entry_end`; LATE: anywhere after the defs).

**Needs.**
1. Not one of the hoisted defs; EARLY: at or after `entry_end` (policy).
2. The address operand is an lval SYMREF and not a local (T is only ever a global address).
3. Integer widths only: the access is one word, so an indexed store with a plain base is equivalent.
4. Delta from `symaddr_find_base` is the byte distance between the entry's address and this store's address.
5. Operands written in the STORE_INDEXED layout, with enough pool room; access marks of the old address operand move to the base.

**Checked by.**
1. lines 247-248.
2. line 249.
3. lines 253-254.
4. line 260; symaddr_find_base.
5. line 262 (`tcc_ir_pool_ensure(ir, 4)`), lines 267-271, line 266.

**Tried.** out/p4_store.c (int, unsigned short, signed char stores beside three `g + n`), out/p8_store2.c (constant source `#12345`, `[h]***DEREF***` source, pointer deref source, narrow deref source, negative and positive deltas), out/p5_store_static.c and out/p13_hidden_write.c (the rewritten store is the only write to a static read elsewhere in the TU): all "same".

**Open.** Nothing checked that the TU-level summaries (write summaries, purity) still see a store to the symbol once it is `STORE_INDEXED [T]`; p5/p13 are the only evidence. `volatile` store through the rewritten form not tried.

## `symaddr_load`

- hash: 8d041fb59f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  LATE only: `V <- [sym+addend]` becomes `LOAD_INDEXED V <- [T, #delta]` with the destination taking the source's width and signedness.

**Needs.**
1. LATE run (the folds that match `[sym]` loads are done).
2. After the hoisted defs; lval SYMREF; not a local; integer width (INT32/16/INT8).
3. Destination width/signedness equal the loaded object's (`new_dest.btype = src1.btype`, `is_unsigned`), since the base carries INT32.
4. Delta and operands as for symaddr_store.

**Checked by.** 1. line 284. 2. lines 286-287, 289-290. 3. lines 305-306. 4. lines 296, 302-310.

**Tried.** NOTHING to try: `tcc_ir_opt_symaddr_cse_late` has no caller (`function_pipeline.c:234` says it is deliberately not invoked; `tcc_ir_opt_symaddr_cse_ex` passes `late = 0`). Line 284 ran in every program; 286-312 never.

**Open.** Dead until the LATE run is switched on; reviewed by reading only. The width guard (line 289) does not know about bitfields or `volatile`; check before enabling.

## `symaddr_ldx_base`

- hash: f58ba89a48
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  LATE only: a LOAD_INDEXED whose base is a non-lval SYMREF gets the hoisted vreg as base; an immediate index absorbs the delta (scale must be 0, result in -255..4095), a register index requires delta 0.

**Needs.**
1. LATE run; not a hoisted def; base is a non-lval, non-local SYMREF.
2. Immediate index: `index + delta` is the new index, the scale is a plain 0 (else the delta would be scaled or the shifted index form needs a register), and the new index is encodable.
3. Register index: delta == 0.
4. The old base's aux bits ride along.

**Checked by.** 1. lines 327-330. 2. lines 339-346. 3. line 363. 4. lines 350, 366.

**Tried.** NOTHING: unreachable (see symaddr_load).

**Open.** Dead code, read only. By reading: sound. `new_base.aux |= src1.aux` also copies the deref-side marks of a non-lval operand, which by the comment at line 226 of tccir_operand.c it does not have.

## `symaddr_stx_base`

- hash: a6eec3a064
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  LATE only: the STORE_INDEXED twin of symaddr_ldx_base (address operand is `dest`).

**Needs.** Same four as symaddr_ldx_base, with `dest` as the base operand.

**Checked by.** 1. lines 379-382. 2. lines 391-398. 3. line 415. 4. lines 402, 418.

**Tried.** NOTHING: unreachable.

**Open.** Dead code, read only; sound by reading.

## `symaddr_assign_src`

- hash: a432cc530c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  LATE only: `V <- sym+addend` (ASSIGN copy of an address) becomes `V <- T`.

**Needs.** LATE run; after the hoisted defs; exact selected entry. **Checked by.** lines 430-431 (`st->late`, `i >= st->num_hoist`, `entry != NULL`); symaddr_find_exact.

**Tried.** EARLY only: `entry` is forced NULL at line 430 in every program; line 432 never ran.

**Open.** Dead branch; nothing.

## `symaddr_param_src`

- hash: 3fdd9047f0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  LATE only: a FUNCPARAMVAL whose source is a selected address symbol takes the hoisted vreg.

**Needs.** LATE run; exact selected entry. **Checked by.** lines 440-441. Leaves `i >= st->num_hoist` to the caller (no FUNCPARAMVAL is among the inserted ASSIGNs, so nothing to check).

**Tried.** NOTHING beyond EARLY runs (line 442 never ran).

**Open.** Dead branch. By reading, for when LATE is enabled: the count that selects an entry includes FUNCPARAMVAL uses (symaddr_collect line 102), but EARLY rewrites none of them, so a symbol used only as call arguments gets a hoisted def and no rewrite (a dead ASSIGN; `changes` may be 0 while the IR grew). out/p15_pair.c (three `puts("hello")`) shows no wrong output.

## `symaddr_cmp_src`

- hash: 3643516dcd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  LATE only: CMP sources that are selected address symbols become the hoisted vregs (both sides).

**Needs.** LATE run; exact selected entry; the CMP's width does not depend on the operand btype (forced INT32). **Checked by.** lines 452-453, 454, 457-458; the width: NOTHING.

**Tried.** NOTHING: unreachable (lines 454-459 never ran).

**Open.** Dead branch; for a 64-bit CMP (pointer-size targets) the INT32 replacement would need a check.

## `tcc_ir_opt_symaddr_cse_ex`

- hash: 69b7703b2a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  Runs the EARLY mode on a caller-owned context.

**Needs.** none beyond the types. **Checked by.** NOTHING (passes `late = 0`, line 479).

**Tried.** Not called by any program path: no caller in the tree (only the declaration in opt/flat/symaddr_cse.h).

**Open.** nothing.

## `tcc_ir_opt_symaddr_cse_mode`

- hash: 82fe566f7e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: deciding

**Says.**  One run: collect, select, insert the hoisted defs, then run the eight generators with a `SymaddrState` (entries, num_hoist, entry_end, late); returns the number of rewrites.

**Needs.**
1. Empty function or failed collect: no change.
2. `num_hoist` = number of inserted defs = index of the first original instruction; the generators' `i >= st->num_hoist` tests rely on it.
3. `entry_end` computed after the insertion (indices shifted).
4. The state outlives the generator run (`entries` is a scoped vector freed on return); `pass_state` restored.
5. `ctx->n` (set at init to the old count) not used by `tcc_ir_opt_run_gens` (it iterates `ir->next_instruction_index`).
6. A selected-but-never-rewritten entry leaves a dead def and returns `changes` possibly 0 — the caller must not treat 0 as "IR unchanged".

**Checked by.** 1. lines 484-485, 488-489. 2. line 490 and symaddr_select/symaddr_insert_defs (same `selected` set). 3. line 497 (after line 491). 4. lines 500-504 (line 487 `scoped_named_vector`). 5. run_gens.c: tcc_ir_opt_run_gens (loop bound `ir->next_instruction_index`). 6. NOTHING.

**Tried.** (2)+(3): out/p16_entry0.c, out/p6_loop0.c, out/p17_label.c: "same". (6): out/p15_pair.c — `puts("hello")` three times selects the string symbol from FUNCPARAMVAL counts alone, an ASSIGN `T <- GlobalSym` is inserted, nothing is rewritten; output "same".

**Open.** (6): the return value says 0 after the IR grew; whether any caller of `tcc_ir_opt_symaddr_cse` (function_pipeline.c) uses the count to skip a later step was not read.

## `tcc_ir_opt_symaddr_cse`

- hash: d0939e35d8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  EARLY run on a fresh context; the entry the pipeline calls at `-O1` and above.

**Needs.** none beyond the types. **Checked by.** NOTHING (NULL guard line 510; init/free lines 513, 515).

**Tried.** Every program (p1-p18).

**Open.** nothing.

## `tcc_ir_opt_symaddr_cse_late`

- hash: 0352f0f7ba
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: trivial

**Says.**  LATE run on a fresh context (lval loads/stores and indexed bases rebased onto hoisted addresses).

**Needs.** none beyond the types. **Checked by.** NOTHING (line 524).

**Tried.** No caller: function_pipeline.c:234 states it is not invoked on purpose (TU-level analyses match SYMREF shapes after codegen). Unreachable, so its rewrites (symaddr_load, symaddr_ldx_base, symaddr_stx_base, symaddr_assign_src, symaddr_param_src, symaddr_cmp_src, the `late` branches of symaddr_store and symaddr_select) cannot be reached by a program.

**Open.** Whether these rewrites are correct if ever enabled is untested; see the sections above.
