# source/opt/ra/load_sink.c

## `ra_and64_test_half`

- hash: e2e376a38c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites a 64-bit `t = x AND C` (one word of C zero), tested only for zero / non-zero, into a 32-bit AND of the relevant word of x, and returns the number of rewrites.

**Needs.**
1. d is a non-lval 64-bit temp, x a 64-bit register value, C a plain constant, no barrel shift on the AND.
2. Exactly one 32-bit word of C is zero, and C is read with the same extension the backend uses.
3. The test sees the value of this AND on every path (nothing enters between the AND and the test, including at a NOP).
4. No other read of t.
5. Every reader of the test's flags asks only EQ or NE (a 32-bit CMP gives a different N for a low-word mask with bit 31).
6. Every entry into the AND (jump, switch, `&&label`, asm goto) lands on the first new instruction, and later targets shift.
7. The first new instruction keeps the AND's is_jump_target.
8. x is not redefined between the AND's position and the new reads of it.
9. The new instructions inherit no side-table annotation.
10. Later users of the CFG tolerate the inserted instructions (the caller does not rebuild it after this pass).
11. The 64-bit shift temp is allocated as a pair.
12. Instruction pointers are not used across the insertion, and the insertion succeeds.

**Checked by.**
1. load_sink.c:495-497
2. load_sink.c:499-501
3. load_sink.c:503-505, 512. Only the test's own is_jump_target is read, not that of a skipped NOP.
4. load_sink.c:520
5. load_sink.c:517-518 for the first reader only; NOTHING for later readers.
6. loop_ir_mutate.c: insert_instr_at (jumps, switch tables); frame.c: tcc_ir_frame_scope_insert (labels)
7. NOTHING: write_instr_at_nop at lines 540/549 clears it on slot i.
8. Position: the new reads are where the AND was (540, 549).
9. loop_ir_mutate.c: write_instr_at_nop, insert_instr_at (fresh orig_index)
10. regalloc.c:284 rebuilds for loop costs when the instruction count differs. The phi loops that use block ranges rely on block_phis being empty (regalloc_entry.c comments; not verified).
11. load_sink.c:535-537
12. load_sink.c:556 re-fetches. The return of insert_instr_at is unchecked (541, 543, 550): NOTHING, only at the operand pool limit.

**Tried.**
- 3 (NOP entry): ternary and if/else joins feeding one test (c.c tern, sel, sel2): same. In the verification run d.c reached the NOP skip (505-506 ran): same; which function of d.c had the NOP was not looked at, nor whether that NOP was a jump target.
- 5: `(t>0)`, `(t==0)`, `(t<0)` on a bit-31 mask and a nested `t<0` on a bit-63 mask (a.c k, c.c sg, sg2): same. These read t more than once, so no shared-flags shape was reached.
- 7: AND at or near loop headers, computed goto labels and switch cases (b.c, c.c lo, hi): same. Codegen and the allocator also derive targets from the jumps and labels, but some peepholes read only the flag (codegen.c:2571, 2721).
- 12: not tried (needs an enormous function).
- Also run, all same: loops with six 64-bit values and a call (d.c pr), asm goto (d.c ag), SETIF forms (d.c se).

**Open.**
- Lines never run (verification run): 502, 507, 516, 519, 525, 534. So the rejection of a non-EQ/NE condition (519) was never exercised.
- Whether any earlier pass can leave two flag readers after one `CMP t,#0`, or a jump-target NOP before the test.
- The programs were not each checked in the dump for a rewrite in every function; the dump was only checked to show the pass firing in a.c and b.c.

## `ra_tmp_into_var`

- hash: 2de3c67ac2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `T <- a op b; V <- T` (op is ADD/SUB/AND/OR/XOR/shift, T read only by the copy) into `V <- a op b` and NOPs the copy.

**Needs.**
1. The op gives the right result when its destination is one of its sources, 64-bit pairs included.
2. T is a plain temporary value, not a memory access.
3. The copy is the next instruction executed after the op.
4. No path enters between the op and the copy, including at a skipped NOP.
5. Hidden entries (computed goto, asm goto, switch table) are flagged as jump targets.
6. The copy writes exactly T's value to a variable or parameter.
7. Op, copy source and copy destination have the same width.
8. Later reads of V do not depend on the signedness of the removed copy's operands.
9. V is not volatile or address-taken (its slot store must stay).
10. Nothing else reads T.
11. The new destination keeps every property of the old operands that codegen reads (e.g. is_complex).

**Checked by.**
1. 440 (tiv_op_ok, 393-403) picks the ops; the pair-overlap guarantee is a comment's claim about regalloc_scan.c, not verified here.
2. 444
3. 447-452
4. 452 for the copy itself; NOTHING for the NOPs skipped at 447-448.
5. 452 relies on is_jump_target set by ir/gen/jump.c, ir/gen/asm.c; computed-goto labels: not traced.
6. 452, 456-460
7. 462
8. NOTHING (470 takes T's is_unsigned; assumes each read carries its own type)
9. 465
10. 467 (406-431); vreg references outside the operand pool not examined.
11. NOTHING (469-470 build a fresh operand and copy only btype and is_unsigned)

**Tried.**
- 4: ternaries, if/else writing one variable, statement expression with an inner label (c3, e3): no hit; no program put a jump target on a NOP between the pair.
- 5: computed goto and asm goto in loops (c3, g1, g2): same, but the rewrite did not run in them.
- 1: 64-bit add/sub/logic/shift with destination equal to a source, under register pressure and with stack parameters (d1, e1, e2): rewrite ran, same.
- 8: mixed signed/unsigned shifts (g2): rewrite did not run (lines 459-473 not reached); narrow types (d3) stopped at 462.
- 11: _Complex int/short/long long add in loops (c1, d2): rewrite did not run on them at coverage level (c1); the -O1 dump of d2 shows complex arithmetic lowered to memory with no vreg destination.

**Open.**
- Lines 458, 466 and 468 never ran: the volatile/address-taken and multiple-use rejections are untested.
- Computed-goto flagging and inline-asm uses of T were not traced.
- d2.c is "o0" in `g` (`_Complex short` parameters): the open report complex-narrow-int-argument-size-differs-caller-callee.md
  (call site passes 8 bytes, callee reads 4; `w` arrives as 3+0i). The same loop on locals is right at -O0 (verifier run), so it
  is not complex-narrow-int-arith-wrong.md and not this function.

## `ra_ls_def`

- hash: f2df17c747
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The vreg an instruction defines (not STORE_INDEXED's base, not a lval dest), or -1.

**Needs.**
1. every op that writes a vreg reports it here (second writers, e.g. UPDATES_SRC, are added by the caller)

**Checked by.**
1. ra_ls_scan:109-110 adds the UPDATES_SRC pointer; irop_dest_defines_vreg covers lval dests

**Tried.**  a1/a2 only exercise it; no op with a hidden second dest found in op_props.

**Open.**  Ops with a second written vreg other than UPDATES_SRC not enumerated.

## `ra_ls_count_ref`

- hash: c099114ea2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts one operand as a reference to its TEMP, saturating at 65535.

**Needs.**
1. every operand slot that can name a TEMP is passed by the caller
2. the count cannot wrap to 2

**Checked by.**
1. ra_ls_scan:98-107 (dest, src1, src2, SLOT3, accum)
2. line 79 saturates

**Tried.**  nothing needed

**Open.**  nothing

## `ra_ls_scan`

- hash: 7188cab11a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills per-TEMP definition site (-1 none, -2 several), operand reference counts and the set of written PARAMs.

**Needs.**
1. every writer of a TEMP/PARAM is recorded, including pointer-advancing ops
2. every reader of a TEMP is counted (refs==2 means load + one store)
3. arrays cover every position

**Checked by.**
1. lines 108-121 via ra_ls_def and IR_HZ_UPDATES_SRC
2. lines 98-107; ra_load_sink windows exclude calls/asm
3. lines 86-87 size ntemp/nparam; lines 117/119 bound p

**Tried.**  a1,a2 (same) ran the scan; lines 107,110,119-120 not reached.

**Open.**  Operands outside the pool slots counted (asm, call lists) not checked; windows exclude them.

## `ra_ls_plain`

- hash: 1c35348776
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain register read of a vreg: no lval, local, llocal, symbol or complex flag.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ra_ls_root`

- hash: b2e25e4ea6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resolves a pointer vreg to (root, constant offset) through copies and constant ADDs, only if the root holds one value over the window (lo,hi].

**Needs.**
1. a TEMP root is single-definition and not defined in the window
2. a PARAM root is never written and never LEA'd
3. the chain only follows 32-bit plain copies and ADD of IMM32
4. returns 0 on hop limit
5. equal roots mean the same base value

**Checked by.**
1. line 152-153 (def_at<0 rejects several/none, window test)
2. lines 146-147
3. lines 158-166
4. line 176
5. by construction; the caller treats different roots as aliasing (breaks)

**Tried.**  a1 (PARAM root, aliasing d/s/o, p-1 via SUB not followed), a2 (TEMP copy chain, ADD offsets): same.

**Open.**  Address taken other than by LEA (checked only for LEA) not examined.

## `ra_ls_bytes`

- hash: 9b7fdb55af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of an INT8/16/32/64 btype, else 0.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ra_ls_access`

- hash: a352146ea2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a LOAD/STORE (or indexed with constant disp, scale 0) through a plain pointer vreg: gives base, displacement and access operand, 0 when width unknown.

**Needs.**
1. the base is a non-lval vreg operand (lval for non-indexed)
2. indexed form has an IMM32 index and zero scale
3. width known and not complex

**Checked by.**
1. lines 205-207
2. lines 214-216
3. line 220

**Tried.**  a1,a2 ran it (same); lines 203,216 not reached.

**Open.**  nothing

## `ra_ls_names`

- hash: ed796cc473
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if any operand of q names vreg v.

**Needs.**
1. every operand slot is inspected (dest, src1, src2, SLOT3, accum)

**Checked by.**
1. lines 228-237 (a false 'no' only declines the sink: base_live)

**Tried.**  a2 ran it.

**Open.**  Only a performance gate: a missed name loses the sink, never changes semantics.

## `ra_ls_frame_slot`

- hash: 9441b0018d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a direct store to a frame slot (not through a pointer).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ra_ls_temp_pos`

- hash: 1953f8290e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  TEMP position of v if within ntemp, else -1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tiv_op_ok`

- hash: 4bde01aaa0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Ops whose destination may equal a source.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tiv_uses`

- hash: d8b6702bc2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts the reads of vr over the whole function, ignoring defining dests.

**Needs.**
1. all operand slots incl. the extra slot of mac/SELECT/indexed ops are counted
2. a lval dest of vr counts as a read

**Checked by.**
1. lines 421-428
2. line 418

**Tried.**  a3.c (added by the verifier): 64-bit `m & (1ULL << 52)` tests (ra_and64_test_half) and a loop accumulator (ra_tmp_into_var) ran 16 of 20 lines (not: 419 lval-dest read, 424, 427-428 extra slot): same at every level.

**Open.**  The lval-dest read (418-419) and the extra-slot count of mac/SELECT/indexed ops (426-428) never ran.

## `ra_load_sink`

- hash: 422a017d04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Before register allocation, moves a LOAD (through a pointer TEMP, or LOAD_INDEXED by a constant) of a
byte/halfword/word down to just in front of the STORE that is its value's only use, when nothing in between may change
what it reads; returns the number of loads moved.

**Needs.**
1. The loaded TEMP has one definition and exactly two references (the load and the store), and is not the base.
2. The window is one block with no branch, join, call, asm, volatile, flag setter/reader, VLA, trap (stop_hz).
3. Nothing in the window redefines the base.
4. Every memory write in the window is a store through a pointer with the same root as the load's to other bytes, or
   (root a PARAM) a direct frame-slot store.
5. Roots hold one value over the window (single-definition TEMP defined outside, or an unwritten PARAM whose address
   is not taken).
6. The move keeps jump-target/alignment marks at their positions and the def_at table right for later loads.

**Checked by.**
1. 285 (li.def_at, li.refs from ra_ls_scan 83-123).
2. 262-264, 294.
3. 308-309.
4. 310-331 (overlap test 328-331; frame slot 312-319).
5. ra_ls_root 138-148 (PARAM pwritten, address taken).
6. 350-370.

**Tried.**  v1.c (verifier): field-by-field struct copy with a 64-bit store in between, an overlapping in-place shift
(p[2] stored before b = p[2] is stored), two params that alias (q == p, q == p + 1), a frame array written between load
and store with a PARAM root, a base advanced after a load, byte/halfword copies with an overlapping byte store: same,
83 of 86 lines ran.

**Open.**  Lines 286 (a TEMP read more than twice), 299 (the RA_LOAD_SINK_WINDOW limit), 348 (base dead after the
load) not run.
