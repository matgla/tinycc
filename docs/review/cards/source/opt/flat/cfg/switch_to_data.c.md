# source/opt/flat/cfg/switch_to_data.c

## `tcc_ir_opt_switch_to_data`

- hash: 96db1a469b
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites+reports

**Says.**  Rewrites a SWITCH_TABLE whose case bodies are all `[NOP] dst <- const; JMP merge` (or the STORE-to-slot form) into one SWITCH_LOAD from a rodata (or data) word table, NOPs the arms (and the join load in STORE form), and returns the number of rewrites.

**Needs.**
1. Every index that reaches the SWITCH_LOAD is in [0, num_entries): the table has no default of its own (comment at 472 says the range-check JMP covers it).
2. Every arm is exactly `[NOP..] ASSIGN/STORE dst<-const; [NOP..] JMP merge` with no jump target inside and a constant that is an IMM32 or SYMREF.
3. All arms have the same dest vreg, btype and merge, and all are ASSIGN or all STORE.
4. Nothing but this table's dispatch enters an arm: no JUMP/JUMPIF/other table/goto, no IJUMP (computed goto), no asm goto edge, no fall-through from the instruction above.
5. A narrow dest or constant takes the word as is (the value fits both types).
6. After the arms are gone, control leaves SWITCH_LOAD for the merge: what follows the dispatch is the merge, or a removable NOP / arm slot that nothing jumps to and that becomes a JMP merge.
7. A body shared with the default (gap entries) survives (the out-of-range branch still enters it).
8. STORE form: the merge slot has one reader, no other writer, its address never taken, the default arm is dead or a matching single STORE.
9. A SYMREF entry gets a relocation, and the table lives in a section the relocation can be applied to.
10. Several SWITCH_TABLEs sharing a table id or an arm are counted (refs per use).
11. 64-bit dest (LP64 only) is not put in 32-bit words.

**Checked by.**
1. NOTHING in this function (472 is a comment); the frontend's CMP+JMP / masking and known_bits provide it. Only checked indirectly: a1/a4/g1 (range checks, masks, 256-entry narrow indexes, min != 0, negative and unsigned-high min) all `same`.
2. switch_to_data.c 292 -> sd_check_case_body 44-115 (NOP skip with is_jump_target 49, op 55, lval 66-73, tag 74-75, jump 103-121).
3. 303-314 (dvr, btype, merge); `d.is_unsigned` of arms is not compared, but one vreg has one signedness.
4. 315 -> sd_body_has_outside_pred 219-231 with refs from sd_count_refs 169-194 (JUMP/JUMPIF/SWITCH_TABLE edges, other tables, fall-through 225-229); IJUMP: 175 + 285. asm goto edges: NOTHING (sd_count_refs ignores INLINE_ASM).
5. 96-100 and sd_imm_fits 20-31; narrow arms 303-307.
6. 433-470 (`after`, `merge_first`, jump_slot, JUMP/JUMPIF scan 460-466). A jump to the slot from another SWITCH_TABLE or asm goto is NOT scanned at 460-466.
7. 540-553 with sd_body_removed 155-164 (never ran, see Tried).
8. 342-418: scan of all operands for slot_vr 377-410. Reached only as far as the scan (no program got the one-reader form through).
9. 508-535 (tbl_has_symref -> data section when share_rodata, greloc 525).
10. 287 / sd_adjust_refs 198-212 (uses count).
11. 421-426 (`#if PTR_SIZE == 8`), 77-82.

**Tried.**
- Dense int switches, min 10, min -30, 0xfffffff0.., 16-entry narrow index types, 256 entries uchar and schar, short/ushort tops (out/a1.c, g1.c): same.
- Narrow dests (uchar, schar, short, ushort, bool, enum, int8_t with out-of-range constants), address-taken narrow dests, volatile dest (d1.c, k1.c, s2.c): same.
- Pointer / function-pointer / string dests (SYMREF arms; 523-527 ran) (a2.c, h2.c): same.
- State machine where dest is also the index, switch in loop (h1.c), default first / in the middle, goto into a case body, fall-through arm, two switches, shared arms (a3.c, h1.c, h3.c, d2.c): same.
- Masked index with gaps and default constants, default as a variable (r1.c): same, lines 544-546 (shared-with-default) never ran: gap tables are refused at 315 or are not tables.
- asm goto into a case label, asm goto after the switch, back edge by asm goto (i1.c, i2.c, i3.c, j1.c, j2.c): verdict `missed`: any function with an asm goto stays out of the rewrite (sd_check_case_body fails for its arms), so condition 4 for asm goto is attacked, not guarded.
- STORE form: params assigned in arms (l1.c, m1.c, m2.c, n1-n3.c, p1.c, o1.c, q1.c): the plain `P1 <- #k [STORE]` arms are refused at 70 (not lval), address-taken ones reached 355-392 but never produced a single lval LOAD join (reads were RETURNVALUE P1 / direct operands, `&P1` still present -> ok=0 at 392). No program ran 394-418 or the rewrite of the STORE form. 903_switch_store_to_data.c in the repo does not reach it either (judged as e0.c: `missed`).
- Known bugs met: none of docs/bugs/README.md (global-sl-fwd-misses-switch-table-targets, iv-init-ignores-switch-and-asm-goto-entry, frame-rpo-ignores-asm-goto-edges are other functions).

**Open.**
- Weak: the STORE form (lines 342-418, 555-559) and the shared-with-default preservation (540-553) never ran in ~35 programs; unreviewed by test, only read. In the STORE form `ok` is also never reset when the join load check at 413 `continue`s after the slot scan (fine, it only continues).
- asm goto edges are not in sd_count_refs; unreachable only because functions with an asm goto seem to fail sd_check_case_body (reason not found; if that changes, an `asm goto` into an arm body would land on a NOP).
- A second SWITCH_TABLE whose target is the NOP slot `s` of the dispatch (line 455-466) is not checked; could not construct one.
- Condition 1 depends on the frontend and known_bits (range check present or index provably in range).

## `sd_imm_fits`

- hash: aff45c4af4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the IMM32's signed 32-bit value is representable in an int8/16/32 of the given signedness, else 0 (0 for any other btype).

**Needs.**
1. bt other than INT8/16/32 gives 0 (safe).
2. For 8/16 bits the range follows is_unsigned of the type being checked.
3. 32-bit always fits (the word is the same bits).

**Checked by.**
1. line 25. 2. lines 29-30. 3. line 27.

**Tried.**  a2.c (signed char constants 100,127,-128,-1) and a1.c (unsigned char 200,255) judged same.

**Open.**  Whether the caller passes the right is_unsigned for a source that is a wider type (src.is_unsigned vs sbt): not examined.

## `sd_alloc_value_table`

- hash: 79bbe10d0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a zero-initialised value table of num_entries operands to ir->switch_value_tables, growing the array, and returns its id.

**Needs.**
1. Grown tail is initialised.
2. values is zeroed.
3. Capacity growth is correct (2*cap+4).
4. num_entries > 0 (malloc of 0 not an issue).

**Checked by.**
1. lines 138-143. 2. line 149 (tcc_mallocz). 3. line 134. 4. caller: tcc_ir_opt_switch_to_data skips num_entries <= 0.

**Tried.**  a2.c ran all 17 lines (two tables).

**Open.**  Growth past the first 4 tables in one function not exercised; new_cap*sizeof has no overflow check (not reachable).

## `sd_body_removed`

- hash: fec42dd4a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 0 when some case m whose target is the default shares an assign or jump with case k, else 1: the body of k must stay.

**Needs.**
1. A body shared with the default must not be NOPed.
2. Sharing is detected via the same assign or jump index.

**Checked by.**
1. lines 160-162. 2. probe_assign/probe_jump hold absolute instruction indices set by the caller.

**Tried.**  a2.c ran the loop (lines 161-162 not reached: no case shared the default).

**Open.**  Shared-with-default path not run; one case sharing the default body with another case partially.

## `sd_count_refs`

- hash: 7e66a70bd1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts JUMP/JUMPIF and every SWITCH_TABLE entry/default edges into each instruction; returns 0 if an IJUMP exists.

**Needs.**
1. An IJUMP makes all labels possible targets.
2. All switch tables' edges count, not only this one.
3. Out-of-range targets are ignored.
4. Other hidden entries (asm goto, setjmp) must not exist in an optimised function or be counted.

**Checked by.**
1. line 175-176. 2. lines 181-190. 3. lines 179, 183, 187, 189. 4. NOTHING here.

**Tried.**  a1.c: goto into a case label (counted via JUMPIF, the rewrite refused): same. asm goto and setjmp not tried.

**Open.**  asm goto targets and setjmp re-entry not checked in this function; whether tcc lowers asm goto to JUMP ops, unknown.

## `sd_adjust_refs`

- hash: cd319ded73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds by x (number of SWITCH_TABLE instructions using table t) times the table's edges to refs.

**Needs.**
1. uses counts every SWITCH_TABLE using table t.
2. Same range filters as sd_count_refs, so -1 undoes exactly what it counted.
3. t is a valid table id.

**Checked by.**
1. lines 200-205. 2. lines 208, 210 (same as sd_count_refs 187, 189). 3. caller passes table_id checked at line 270 range.

**Tried.**  a1.c/a2.c: all 13 lines ran, same.

**Open.**  A table shared by two SWITCH_TABLE instructions not produced.

## `sd_body_has_outside_pred`

- hash: 7360a2ef50
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any outside edge or a fall-through from the previous real instruction reaches the case body [target..jidx].

**Needs.**
1. No ref edge into any body instruction.
2. Fall-through from the previous non-NOP instruction is excluded.
3. target-1 skipping NOPs lands on a real instruction or start.

**Checked by.**
1. lines 221-223. 2. lines 226-229. 3. line 226.

**Tried.**  a1.c: goto to the case label: reached line 223? goto case refused; same. Lines 227-229 never ran.

**Open.**  Fall-through case (227-229) not run: a case preceded by a non-terminating instruction.

## `sd_check_case_body`

- hash: 7b83aeb61b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  When it returns 0: the case at `target` executes only one constant `ASSIGN` (to a non-lvalue vreg) or `STORE` (to a vreg-backed home slot) followed by `JUMP merge`, with no interior `is_jump_target`, and outputs `dest`, `val`, `merge`, `assign_idx`, and `jump_idx`.

Its single caller `tcc_ir_opt_switch_to_data` relies on 0 to pack `val` into a 32-bit `.rodata`/`.data` table for `SWITCH_LOAD` and NOP the case body. Returning 1 is always safe.

**Needs.**

1. `target` is in `[0, n)` and, after leading `NOP`s, hits `TCCIR_OP_ASSIGN` or `TCCIR_OP_STORE` at `idx < n`, followed past `NOP`s by `TCCIR_OP_JUMP` at `jidx < n` with `merge` in `[0, n)`.
2. No interior instruction in `(target .. jidx]` is entered from outside (no `is_jump_target` on `idx` if `idx > target`, nor on `idx + 1 .. jidx`).
3. `dest` is a non-lvalue vreg (`ASSIGN`) or a `STORE` into a real vreg-backed home slot (`is_lval`, `vreg >= 0`, not `llocal`, tag `STACKOFF` or `VREG`).
4. `src` is a 32-bit constant (`IMM32` or 32-bit `SYMREF`) and not an lvalue/memory read (`!is_lval && !irop_is_llocal`).
5. The constant `src` fits the width and signedness of `dest` (and the 32-bit `SWITCH_LOAD` word matches what `ASSIGN` or `STORE` + join `LOAD` would produce, including narrow/64-bit/FP types).
6. For `STORE`, `dest` is not `volatile` (the rewrite drops the `STORE`s and the join `LOAD`).

**Checked by.**

1. Lines 39-40 (`target` bounds), 44-56 (skip leading `NOP`s, require `ASSIGN` or `STORE`), 103-121 (skip trailing `NOP`s, require `JUMP` with `0 <= merge < n`).
2. Lines 49-50 (`idx` if `idx > target`), 105-106 (`idx + 1 .. jidx`); caller `tcc_ir_opt_switch_to_data`:315 additionally runs `sd_body_has_outside_pred` over `[target .. jidx]`.
3. Lines 66-73 (`ASSIGN` checks `!dest.is_lval`; `STORE` checks `dest.is_lval && irop_get_vreg(dest) >= 0 && !irop_is_llocal(dest)` and `STACKOFF`/`VREG`). Caller `tcc_ir_opt_switch_to_data`:332 rejects `common_dest_vr < 0` for `ASSIGN` and lines 376-419 verify single `LOAD` / non-escaping home slot for `STORE`.
4. Lines 74-84 (`tag == IMM32` or `SYMREF`, `#if PTR_SIZE == 8` excludes `SYMREF`, `!src.is_lval && !irop_is_llocal(src)`).
5. `ASSIGN`: lines 92-101 require `narrow_ok` (`tag == IMM32` and `sd_imm_fits` on both `src` and `dest`) or `INT32`/`FUNC` on both `dest` and `src`. `STORE`: **NOTHING** — lines 92-101 are skipped for `TCCIR_OP_STORE` (and on `PTR_SIZE == 4`, `tcc_ir_opt_switch_to_data`:421-426 does not reject `IROP_BTYPE_INT64` either).
6. **NOTHING** in `sd_check_case_body` (nor `tcc_ir_opt_switch_to_data`:376-419) checks `!irop_access_is_volatile(dest)` on `STORE`.

**Tried.**

- 5 (`STORE` skipping 92-101): `out/sd_inline_narrow_sj.c` and `out/sd_inline_asmgoto.c` (exercised `STORE` form via `static inline` return slots inside `setjmp`/`asm goto` functions, lines 69-70, 72 ran; `48/61` lines in `sd_inline_store.c`, `49/61` in `sd_cover_edges.c`): `same` in QEMU (`block.c`:560-563 widens narrow inline return slots to `VT_INT`, `sra.c`:673-686/3040 converts narrow SRA stores to `ASSIGN` or widens to `INT32`, and `long long` / `float` constants use `IROP_TAG_I64`/`IROP_TAG_F32` rejected at line 75). Note: `out/sd_inline_store.c` reported `irexec` on `test_inline_plain` in `ssa:guard_collapse` (covered by `guard-collapse-cleanup-under-switch-table.md`), while QEMU output matched hosts.
- 6 (`volatile` `STORE`): `out/sd_store_volatile.c` (`volatile signed char`/`unsigned char`/`short`): `same` — `vstore.c` emits `ASSIGN` with `dest.is_lval == 1` for local `volatile` variables, which line 67-68 rejects.

**Open.**  Whether any frontend or IR pass can produce a `TCCIR_OP_STORE` with `vreg >= 0` (`is_lval == 1`) and `IMM32` `src` whose `dest.btype` is `INT8`/`INT16`/`INT64` or `volatile`, bypassing `block.c`:561 / `sra.c`:3040 / `vstore.c`:1757; lines 40, 53, 84, 99-100, 117, 121 were not hit in valid C runs.
