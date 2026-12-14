# source/opt/flat/fusion/cmp_imm_swap.c

## `tcc_ir_opt_cmp_imm_adjust`

- hash: 5d070244eb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Moves a 32-bit CMP constant that does not encode by +1 or -1 to one that does, and turns every reader's ordering condition into the equivalent strict or non-strict one.

**Needs.**
1. src1 is a value and src2 a plain 32-bit constant; the compare is 32-bit.
2. No barrel shift changes the right-hand side.
3. The new condition with C+dir equals the old one with C, in the same signedness.
4. C+dir does not wrap for that signedness.
5. EQ, NE and every other non-ordering condition refuse the rewrite.
6. Every reader of these flags is collected and rewritten, including readers beyond a JUMPIF on either edge.
7. No collected reader can be reached with another compare's flags.
8. Ops stepped over (ASSIGN, SETIF, SELECT) preserve the flags.
9. The condition is read from and written to the right slot, in the same token encoding.
10. The backend encodes the new constant with the same flag meaning.

**Checked by.**
1. 310, 312.
2. 312.
3. 268-286.
4. 289-295, 340.
5. 276, 284, 339-340.
6. 116-147 up to the first JUMPIF (more than 8 readers or an unknown op refuses). Past a JUMPIF: NOTHING in the function (128 assumes it). Only the order of passes: `regalloc.c: tcc_ir_backend_regalloc_pipeline` runs ra:redundant_cmp, which makes shared flags, after both calls.
7. 105 with 53-83 (IJUMP and SWITCH_TABLE fall back to is_jump_target).
8. NOTHING here; relies on codegen (comment at 86-90).
9. 155-169.
10. 315-321 (`arm-thumb-emit.c: tcc_gen_machine_alu_takes_imm`); the flag meaning of the CMN form is left to the backend.

**Tried.**
- 6: three-way if/else on one pair, signed and unsigned (b.c); switch case ranges and loops (c.c, d.c): same. Read `gcase`: a CMP per branch. Read `sv_try_fold_regreg`: it folds the branch and does not share flags.
- 8: SELECT/SETIF with 64-bit and float arms, several readers of one compare (a.c, d.c): same.
- 3, 4, 10 (guarded, also attacked): 14 constants with neighbours, 0x7fffffff and 0x80000001 included, all four signed and unsigned orderings (a.c): same.
- 7: computed goto (d.c f2): same.

**Open.**
- 6 is attacked, not guarded: I did not search every pass before register allocation (or the front end) for a CMP with two readers split by a JUMPIF. A new producer, or moving redundant_cmp earlier, would break it silently.
- I did not check from the dumps which readers each program gave the pass; only line coverage (45 of 46; line 313 never ran).
- asm goto into a reader is not in the entry map; not tried (a C label is unlikely to sit between a CMP and its reader).

## `tcc_ir_opt_cmp_imm_swap`

- hash: 389506553f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For each 32-bit CMP with an immediate first and a non-immediate second operand, it exchanges the operands and mirrors the condition of every collected flag reader; returns the number of compares swapped.

**Needs.**
1. Mirrored conditions are equivalent for the exchanged operands, signed and unsigned.
2. No reader of these flags lies past a JUMPIF, on either its fall-through or its taken edge.
3. No collected reader can be reached with flags from another instruction.
4. Every op walked past preserves the flags and does not read them.
5. Every op that ends the walk kills the flags before any later read.
6. Control does not leave the walk by an unvisited edge.
7. A src2 shift annotation is not moved onto the other operand.
8. The compare is 32-bit.
9. The reader's condition is read from and written to the correct slot.
10. If one reader cannot be mirrored, nothing is changed.
11. Later codegen handles the new `x, #c` shape correctly with the mirrored condition (including `#0` flag reuse).

**Checked by.**
1. cond_util.c: swap_cond_token (line 149); unknown tokens give -1, tested at cmp_imm_swap.c:221.
2. NOTHING. Line 128 returns at the first JUMPIF; the comment at line 124 is only a claim. ra:redundant_cmp creates such readers, but regalloc.c runs it after this pass.
3. Line 105, with the map from lines 59-80. INLINE_ASM goto targets are not in the map (see Open).
4. Lines 113-122 and 147. For ASSIGN this rests on the backend lowering it without writing flags (comment at lines 86-89 only).
5. Lines 132-139.
6. Line 147 (JUMP, IJUMP, SWITCH_TABLE); JUMPIF is condition 2.
7. Line 201.
8. Line 194.
9. Lines 157-159 and 165-168.
10. Lines 212-228.
11. NOTHING in this function (codegen.c).

**Tried.**
- 2: `if (c<=x) { if (c<x) }`, `!=` then `<`, goto chains, m=c<x then `if (c<x)`: pre-pass IR kept a CMP per reader; same.
- 3: loops, branches and computed goto around constant-first compares: same.
- 4: SETIF/SELECT with copies between, loop phi copies: same (ASSIGN between CMP and reader was not confirmed in a dump).
- 11: x-y, x+y, x&y, x<<1 compared with 0, using wrapping unsigned arithmetic at the integer extremes: same.
- 7 (guard exercised, line 202): `c<(x<<3)` with c a same-constant phi: compare left unswapped, same.

**Open.**
- Weak on 2: no program produced two readers across a JUMPIF at this point, so the early return was never tested against one. Only part of the earlier passes were searched.
- asm goto landing between a CMP and its reader was not run.
- Not run: lines 176, 217-218 (non-immediate condition), 223-224 (unmirrorable token). The 64-bit refusal (line 195) ran only in c.c.
- codegen.c flag-reuse and cbz paths were not read.

## `cis_build_entry_map`

- hash: 858a271856
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a bitmap of instruction indices that are targets of a JUMP/JUMPIF present now (or, if the function has an IJUMP/SWITCH_TABLE, also every stale is_jump_target bit).

**Needs.**  
1. Every index control can enter other than by fall-through is set.
2. JUMP/JUMPIF dest imm32 is an instruction index.
3. Bitmap holds n bits (n+7)/8 bytes, zeroed.

**Checked by.**  
1. Lines 67-74 for direct branches; 62-65 and 77-80 for computed jump / switch table via is_jump_target. asm-goto targets and setjmp re-entry: NOTHING in this function (no func_has_asm_goto / func_has_label_addr test).
2. line 72-74 range check t in [0,n).
3. line 56 (tcc_mallocz zeroes).

**Tried.**  asm goto: an INLINE_ASM with goto targets is not a JUMP, so its labels are only in the map if some IJUMP also exists. A label between a CMP and its reader is not producible from ordinary C, and I did not build an ARM asm-goto program (no host for it). Verification: out/a1.c (cmp_imm_adjust, direct branches only: 17 of 22 lines) and out/a2.c (cmp_imm_swap of sccp's `0 < P0` loop guards, with a switch table in inv_sw: 21 of 22 lines, the is_jump_target fallback 77-80 ran): same at every -O.

**Open.**  Whether asm goto targets can ever sit between a CMP and its reader after earlier passes; whether is_jump_target is set on asm-goto labels.

## `cis_reader_cond`

- hash: 6b6a685fd6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the condition operand of a flag reader: cond slot for SELECT, src1 otherwise.

**Needs.**  
1. q is SETIF/JUMPIF/SELECT.
2. SELECT keeps its cond at operand_base+3.

**Checked by.**  
1. cis_collect_readers only returns those three ops (cmp_imm_swap.c: cis_collect_readers).
2. tccir_operand.c: tcc_ir_op_get_cond, per IR op comment in tccir.h.

**Tried.**  Verification: a1.c (SETIF, JUMPIF and SELECT readers of cmp_imm_adjust: all 4 lines, the SELECT cond slot included), a2.c (cmp_imm_swap: src1 readers): same.

**Open.**  nothing

## `cis_set_reader_cond`

- hash: a1a8f050ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Writes a new cond immediate into the reader's cond slot (SELECT accum slot, else src1).

**Needs.**  
1. Same op set as cis_reader_cond.
2. Slot written is the slot read by cis_reader_cond.
3. The new operand fits the slot (imm32, same btype).

**Checked by.**  
1. cis_collect_readers.
2. Both use operand_base+3 for SELECT and src1 otherwise.
3. callers build irop_make_imm32 with the old btype.

**Tried.**  Verification: a1.c `sel`/`sel2` (SELECT, accum slot) and the SETIF/JUMPIF readers: all 6 lines, same; a2.c the swap rewrites (src1 only): same.

**Open.**  nothing

## `cia_adjacent`

- hash: b15ad405ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a relation token to the one equivalent against C+dir (LE->LT etc.), or -1 for EQ/NE/others.

**Needs.**  
1. Token values 0x92..0x9f are the LT/GE/ULT/UGE/LE/GT/ULE/UGT tokens.
2. dir>0 maps LE/GT to LT/GE; dir<0 maps LT/GE to LE/GT (x<=C == x<C+1, x<C == x<=C-1).

**Checked by.**  
1. Table (lines 272-284), per swap_cond_token naming.
2. Lines 270-285 are mathematically right in both signedness classes.

**Tried.**  Verification: a1.c ULE/UGT/ULT/UGE/LE/GT/LT/GE against 0xffff / 0x10001 / 0xfeffff / 0xff000001 / 0x80000001 / 0x7fffffff over 18 edge values: 12 of 14 lines (not 283-284: the dir<0 UGE case and default never reached; why not traced), EQ refused, same.

**Open.**  nothing

## `cia_no_wrap`

- hash: 7de3d45024
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether C+dir does not overflow in the signedness of tok.

**Needs.**  
1. Signed vs unsigned classification matches the token.
2. Boundary constants: signed max / min, unsigned max / 0.

**Checked by.**  
1. line 291 lists the four unsigned tokens, same as cia_adjacent.
2. lines 293-294 correct.

**Tried.**  Verification: a1.c signed `x <= 0x7fffffff` (C+1 wraps: refused), unsigned `x <= 0x7fffffff` (allowed), signed `x >= / < (int)0x80000001` (C-1 = INT_MIN, allowed): all 5 lines, same.

**Open.**  Callers (cmp_imm_adjust loop 336-341) test every reader (ok && in loop condition), so a failed reader is not overwritten. Nothing open.

## `cis_collect_readers`

- hash: d87ce0a3e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Walks forward from a CMP and returns how many SETIF/SELECT/JUMPIF readers use its flags (stored in `readers`), or -1 if the set cannot be fixed; 0 means no reader was found.

**Needs.**
1. Every instruction that reads this CMP's flags is in `readers`: on the fall-through path and on the taken path of a JUMPIF.
2. No instruction between the CMP and a listed reader writes the flags (the callers rewrite the conditions and swap the operands).
3. No path enters the walked range from outside carrying other flags (jump target, computed-goto or switch-table entry, asm goto, setjmp re-entry).
4. A reader list that overflows `max_readers`, or any unknown op, makes the walk bail with -1.
5. The walk ends only where the flags really die (CMP, TEST_ZERO, call, return, trap), or at a JUMPIF.
6. The instructions passed through (NOP, ASSIGN) do not write the flags.

**Checked by.**
1. NOTHING for what follows a JUMPIF. Line 128 returns at the first JUMPIF, and the comment on line 124 says nothing downstream reads the flags. That holds for the taken path only if the target has its own CMP. It holds for the fall-through only if the next flag user has a fresh CMP. No line checks either. Readers before the first JUMPIF: lines 116-121.
2. Lines 132-139 (a flag writer ends the walk), and line 147 (any other op bails out).
3. Line 105 for ordinary targets, via `cis_build_entry_map` (line 53ff, targets of JUMP/JUMPIF at 67-74). IJUMP and SWITCH_TABLE make it fall back to the `is_jump_target` bit (lines 62-66, 77-80). Nothing for setjmp re-entry, but a call ends the walk first (line 134).
4. Lines 118 and 125 (overflow), line 147 (unknown op).
5. Lines 132-139.
6. Line 114 relies on the claim in the comment on lines 86-88 that ASSIGN lowers to `mov`. Nothing in this function checks that. A constant ASSIGN may become `movs`, which does write the flags, or a load.

**Tried.**
- Condition 1: programs with chained compares of a constant `k=p?4:4` (sccp folds it to a first-operand constant) against x: `if (k<x) .. else if (k==x)`, repeated `k<x`, setif/select/jumpif mixes, a compare used again after a store, loops, computed goto. All gave "same" (out/c1.c, c2.c, e1.c, e2.c, f1.c, f2.c). The frontend and the CMP-deduplicating passes always put a fresh CMP before each reader, so I found no IR where a reader follows a JUMPIF without its own CMP.
- Condition 6: line 114 ran in no program (reached 12 to 21 of 27 lines). Phi copies between the CMP and the JUMPIF did not occur in the IR I dumped (out/d2.txt). `movs` as an ASSIGN lowering was not tried.

**Open.**  Weak: lines 113-114 (ASSIGN), 119, 126 and 150 never ran. Whether an ASSIGN between CMP and reader can exist after register allocation is unknown. I did not try the swap pass on IR from `tir` files, where a reader after a JUMPIF could be written by hand. setjmp and asm goto entries were not tried.
