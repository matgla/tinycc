# source/opt/flat/memory/global_base_share.c

## `tcc_ir_opt_global_base_share`

- hash: 5c373aabe1
- status: draft
- report: global-base-share-base-across-setjmp.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  In a run of up to 16 stores to int/int64/float/double globals of one section that lie within ±1020 bytes (multiple of 4) of the first one, it inserts one LEA of the first global's address before the run and turns each store into a STORE_INDEXED off that base.

**Needs.**
1. The pass is on, and the function has no indirect jump, switch table or switch load (an entry into the middle of a run that no flag shows).
2. Each store of the run is a plain STORE straight to a symbol (addend 0), 32/64-bit int or float, with the width of the destination equal to the width of the value (STORE_INDEXED takes the width from the value).
3. Each symbol is a defined, non-weak, non-volatile, non-struct object in an allocated writable section: its place next to the first one is then fixed at link time and nothing can replace it.
4. Same section, and the offset is the difference of `st_value`s, which are final when the pass runs, within ±1020, multiple of 4.
5. The LEA runs on every path to every store of the run: the first store is not a join, no join (also not a NOP one) inside the run, no jump, call, return or inline asm inside it; the jump targets are the real ones.
6. Nothing inside the run comes back a second time (`__builtin_setjmp` = TCCIR_OP_SETJMP, NL_SETJMP), because the base temp is live across it and the register allocator does not keep a TEMP safe over a second return.
7. The base temp survives in its register over every other op inside the run (ops that call a helper without being a call: soft float, 64-bit divide, VLA).
8. After the insert, the indices of the run, the jump targets, labels and the target bitmap are right.
9. Every later analysis that names a global by its symbol still knows that a STORE_INDEXED off the first symbol writes the neighbouring one.
10. The per-access properties of the replaced store are kept: volatile access through a cast pointer, alignment hints.

**Checked by.**
1. global_base_share.c:100 and 108 (IJUMP, SWITCH_TABLE, SWITCH_LOAD).
2. global_base_share.c:38-39, 42-48 (btype), 52 (addend), 117; the value operand is copied whole at 208 and 217.
3. global_base_share.c:55-72 (volatile 55, struct 58, undefined/COMMON/ABS 63-67, weak 69, writable and allocated 72). `finalize_tentative_definitions` (alloc.c) runs before the deferred bodies; a tentative (COMMON) object is refused at 66.
4. global_base_share.c:165 (section), 167-172 (delta).
5. global_base_share.c:120 (first store), 142 (a join, also a NOP, ends the run), 148-155 (jump, call, return, asm); `gbs_jump_targets` 79-93 rebuilds the real JUMP/JUMPIF targets (112); an asm goto label only through the `is_jump_target` flag (112, 142), which `tcc_ir_mark_hidden_targets` (compact_nops) sets.
6. NOTHING. Neither the list at 148-155 nor 108 names SETJMP/NL_SETJMP; the comment at 157 ("RA manages base-reg liveness") is a claim. Hit: global-base-share-base-across-setjmp.md.
7. NOTHING in this function (157 is a claim); the register allocator is meant to do it. Not found wrong, see Tried.
8. global_base_share.c:193-202 with `insert_instr_at` (loop_ir_mutate.c: fixes JUMP/JUMPIF and switch tables, the asm goto labels are anchored to the instruction, `tcc_ir_label_insn`); 197-200 shift the run; 201-202 rebuild the bitmap.
9. NOTHING in this function; guarded in the readers: dead_global_stores.c (linker addresses), load_cse.c `lcse_addr_confined` and licm.c `glh_addr_confined_sym` (`saw_var`), mem_ssa.c `msa_def_loc` (STORE_INDEXED is UNKNOWN).
10. 208, 217 copy the value operand; the base operand is a fresh vreg (214-216), so `align4` is off and nothing pairs into STRD (safe). The volatile access mark: NOTHING.

**Tried.**
- Deltas -1016, +1016, +1020 and -1020 with int32, int64, float, double: out/p1.c, p3.c, p5.c, p6.c, p27.c: same (the codegen copes with the large negative offsets).
- Many value kinds in one run: immediates of every width, `&global`, `&local`, params, results of soft-float and 64-bit divide between the stores (out/p9.c, p10.c, p11.c): same.
- Struct copy, VLA, alloca, 64-bit shifts between the stores (out/p18.c, p19.c): same.
- 20 stores in a row (the cap 16, out/p27.c); a run in a loop with the global read at the top and after (p23.c); reads of the neighbour after the run, behind a join, through a pointer parameter (p24.c, p25.c, p26.c): same.
- asm goto: a label on the first store, on a later one, forward and backward (p7.c, p8.c, p20.c): same, the label flag ends the run.
- Tentative definitions placed in the other order, and defined after the function (p21.c): same.
- Packed (unaligned) globals (p16.c, p17.c): the run is not paired into STRD, same code shape.
- A `volatile` access through a cast pointer to a plain global, written twice in one run (out/v1.c, assembly only): the first store stays, so the mark seems kept; not a judged program.
- An `alias` symbol in the run (out/p22.c): "hit", but also with `TCC_DISABLE_PASS=global_base_share`: the known bug global-sl-fwd-ignores-alias-symbol.md, not this pass.
- `if (__builtin_setjmp(buf) == 0)` (out/p12.c): same, the compare and jump end the run; with the result unused (out/setjmp_base.c, out/p14.c): hit, condition 6.

**Open.**
- NL_SETJMP (nested function with `goto` to a parent label) has the same shape as condition 6; clang cannot compile nested functions, so the judge cannot show it.
- PIC and GOT builds (the judge builds -fno-pic): a default-visibility global can be interposed in a shared object, and the pass does not look at it. -fcommon, --gc-sections and -fdata-sections not tried.
- The flags (`sr->flags`) of the other symbols in the run are ignored; only the first one's go to the LEA. No program shows a difference.
- Lines not run in any program: 99-101, 109 (the early returns), 185 and 195 (allocation failure); 121, 126, 164-166 (jump-target store, unusable second store) ran only in some programs.
- Condition 7 rests on the register allocator; only the ops listed in Tried were tried.

## `gbs_get_store_symref`

- hash: 4197ec8677
- status: draft
- report: gbs-store-into-dropped-static.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Validates a `TCCIR_OP_STORE` whose `dest` is a non-volatile, non-struct, defined, non-weak, writable `SHF_ALLOC` `SYMREF` lvalue with `addend == 0` and matching `INT32`/`INT64`/`FLOAT32`/`FLOAT64` `btype`s, returning its `IRPoolSymref` and `ElfSym`.

**Needs.**
1. `q->op == TCCIR_OP_STORE` and `dest` is `IROP_TAG_SYMREF` with `is_lval`.
2. `dest` and `src1` `btype`s match and are in `{INT32, INT64, FLOAT32, FLOAT64}`.
3. `sr->sym` is non-NULL, `addend == 0`, not `VT_STRUCT`, and store is not volatile (`sym->type.t & VT_VOLATILE` and `dest.is_volatile`).
4. `esym` is defined (`!= SHN_UNDEF`, `SHN_COMMON`, `SHN_ABS`, `< nb_sections`), not `STB_WEAK`, in a `SHF_ALLOC | SHF_WRITE` section, and remains allocated at that offset (not dropped by `-fdrop-unused-statics`).

**Checked by.**
1. `global_base_share.c:36-40`
2. `global_base_share.c:42-48`
3. `global_base_share.c:49-59` (checks `sym->type.t & VT_VOLATILE` at 55; NOTHING for `dest.is_volatile` / `tcc_ir_instr_access_is_volatile`, and caller line 214 drops `is_volatile` on `STORE_INDEXED`)
4. `global_base_share.c:60-73` (NOTHING for `-fdrop-unused-statics` — `gbs-store-into-dropped-static.md`).

**Tried.**  `out/test_gbs_vol_tent.c`, `out/test_gbs_vol_check.c`, `out/test_gbs_docse_cov.c` (`weak`, `COMMON`, `volatile`, `addend != 0`, `int64_t`, `double`, tentative static — 28/38 lines, all `same`).

**Open.**  `dest.is_volatile` is dropped in `global_base_share` by inspection (`out/test_gbs_vol_check.c` ran `same`); `gbs-store-into-dropped-static.md` is open.

## `gbs_jump_targets`

- hash: a8912b7df9
- status: draft
- report: gbs-store-into-dropped-static.md, global-base-share-base-across-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a zeroed bitmap with a bit set for the destination index of every JUMP/JUMPIF in range [0,n).

**Needs.**
1. Every JUMP/JUMPIF target index in [0,n) gets its bit; out-of-range targets are ignored safely.
2. The bitmap size covers index n-1 ((n+7)/8+1 bytes) and is zeroed.
3. Targets of other control transfers (asm goto, IJUMP, switch table, label address) are covered, by this function or by its caller.
4. The bitmap is not stale: the caller rebuilds it after inserting the LEA (indices shift).

**Checked by.**
1. global_base_share.c:86-90.
2. global_base_share.c:82 (tcc_mallocz zeroes).
3. NOTHING in this function for asm goto (only JUMP/JUMPIF read, line 86). IJUMP/SWITCH_TABLE/SWITCH_LOAD: caller global_base_share.c:108 bails out. asm goto: only `is_jump_target` in GBS_IS_TARGET (caller :112) might cover it, unverified.
4. global_base_share.c:202 (caller rebuilds after insertion).

**Tried.**
3. out/agoto1.c: asm goto whose label sits on a cluster of global stores: judge "same" (9 of 10 lines ran); the label store was not wrongly clustered.

**Open.**  Whether is_jump_target is always set on asm goto targets was not traced. Setjmp re-entry (known report global-base-share-base-across-setjmp.md) is not covered by this bitmap. Weak: one program.
