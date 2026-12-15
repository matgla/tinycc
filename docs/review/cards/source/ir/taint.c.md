# source/ir/taint.c

## `tf_encode`

- hash: 7f84e45046
- status: draft
- report: taint-param-past-7.md, taint-addr-of-pointer-local.md, taint-sret-copy-o0.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites a function's raw IR (before any pass) into the compact TaintFn the taint analysis walks: variables, calls with their arguments by call_id, instructions, inlined-call records and the CFG; NULL when there is nothing to keep.

**Needs.**
1. Every variable, parameter and temporary named in the IR gets a slot (nvar, nparam, ntemp cover all uses).
2. Every call and FUNCPARAMVAL is mapped to its call by call_id, the argument index kept inside nargs.
3. Every operand keeps what the analysis must tell apart: immediate, temp, slot, frame object, global (+addend), value vs address (lval).
4. Address-of a variable (a non-lval vreg operand) stays an address, not a copy of the value.
5. Frame slots holding a parameter (-O0 spills, sret pointer) stay connected to the parameter.
6. Every parameter the analysis can be asked about is representable (index below TM_NPARAM, or flagged).
7. Inlined calls: end position, result vreg and argument operands recorded and ordered by end.
8. Stores, defs, returns and calls become TI_STORE/TI_DEF/TI_RET/TI_CALL with the right sub-kind (move/add/sub).
9. scanf-style text arguments are computed after the format argument is known.
10. The CFG (blocks, successors, rpo) matches the instruction indices; main's argv slot is found.
11. No NULL-return when something can be reached (no call, no inline, no param means nothing to track).

**Checked by.**
1. 862-893 tf_scan_vreg over dest/src1/src2 and inline records; tf_vreg 693-703 drops out-of-range ids.
2. 881-886 maxid, 912-924 cmap/na with TF_MAX_ARGS cap (922), 1005-1014.
3. tf_op 708-744, tf_frame 671-684.
4. NOTHING
5. NOTHING
6. NOTHING
7. 957-969 and 974-995 (insertion sort by pos).
8. 1028-1073.
9. 1076-1084 (after all calls' args are encoded).
10. 1087-1115 tcc_ir_cfg_build; 894-899 argv_slot.
11. 901-905 (maxid < 0, no inline, no param).

**Tried.**
4. out/x3.c (char **q=&p; *q=getenv; printf(p)) and out/w2.c (callee sets *o): no warning, printf(*q) warns: defect taint-addr-of-pointer-local.
5. out/v3.c (struct returned by value, sret pointer in StackLoc[-4]): silent at -O0, warns at -O1: defect taint-sret-copy-o0 (out/u2.c, v2.c, v4.c variants).
6. out/s1.c, s3.c (8th parameter): silent; out/s4.c (7th) warns: defect taint-param-past-7.
Also fine: out/p2, p3, p5, q1, r7 (up to 7 params), u1, u3-u8 (global writer, loop, goto, inline, varargs, tainted_arg(8), 32-bit cast of 64-bit value), s2 (pointer copies) at -O0/-O1/-O2.

**Open.**  Whole function read (842-1121). The three defects' root causes are hypotheses from the IR dumps, not confirmed in the interpreter (op_val/op_fill/tl_of, lines 1384-1470, only skimmed). Not tried: encoding with more than TF_MAX_ARGS (32) arguments, taint_inl with pfo/pvreg mixes, the cross-unit record round trip of tf_encode's output.

## `taken_op`

- hash: 2798ed857c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a function symbol named as an operand (other than as callee) as address-taken, with its type shape.

**Needs.**  1. every operand position that can hold a function address is scanned (src1/src2 of non-call ops, FUNCPARAMVAL arg)
2. only real functions are recorded

**Checked by.**  1. taint.c: tf_encode 867-880 (dest never holds an address; callee src1 and call-id src2 skipped on purpose)
2. lines 518-520

**Tried.**  t5-t8 (static table, const struct table, block-scope extern, via volatile) all warn at every level.

**Open.**  Addresses taken in code the encoder drops (dead functions) are not seen; harmless.

## `taken_data`

- hash: 4f8b1eee29
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records functions whose symbols are relocation targets of data sections as address-taken.

**Needs.**  1. every relocation of an initialised table is seen
2. symbol index maps to the Sym via s->c

**Checked by.**  1. lines 536-549
2. line 552

**Tried.**  t5, t6 (static local table, const struct table) warn.

**Open.**  Relocations against section symbols + addend are not examined.

## `tu_sum`

- hash: 5ef87e8707
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks up or creates (open-hash, doubling) the summary of function token TOK.

**Needs.**  1. table never full before the probe
2. rehash keeps all entries

**Checked by.**  1. line 562 (load <= 1/2)
2. lines 568-574

**Tried.**  Ran in all programs; only the first allocation (cap 0 -> 64) ran, the rehash of old entries (lines 569-573) ran in none (verdicts); no failure seen.

**Open.**  Growth past 64 entries not exercised.

## `tf_free`

- hash: 2283b25163
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees a TaintFn's arrays and itself.

**Needs.**  every owned pointer is listed

**Checked by.**  lines 592-604 (not checked for fields added elsewhere)

**Tried.**  Not observable by the judge.

**Open.**  Leaks not checked.

## `tcc_ir_taint_unit_free`

- hash: edd82f5f37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all unit taint state and zeroes tu.

**Needs.**  every owned pointer freed once

**Checked by.**  lines 609-623

**Tried.**  Ran in every program; no crash.

**Open.**  Not checked that TaintSum has no owned members.

## `glob_key`

- hash: dfb8ac8952
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Interns a global's identity: name for non-statics, name+ELF index for statics, pointer as last resort.

**Needs.**  1. same global gives same key
2. different statics of one name differ
3. buf is big enough

**Checked by.**  1. lines 644-650
2. line 647 (index)
3. snprintf/pstrcpy truncate; long names (>300) would truncate equal prefixes, NOTHING

**Tried.**  block statics of the same name warn independently; names >300 not tried.

**Open.**  Truncation collision of long names.

## `tf_glob`

- hash: 9cbabfa878
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of global S in the function's table, added if new.

**Needs.**  key identity; gsym kept parallel to glob

**Checked by.**  lines 657-667

**Tried.**  Ran in all programs.

**Open.**  nothing

## `tf_frame`

- hash: abf7472155
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes a frame offset as a TK_FRAME operand in the innermost declared object holding it.

**Needs.**  object ranges are right; sibling scopes sharing a slot map to the later object consistently

**Checked by.**  lines 676-682

**Tried.**  t11 (sibling blocks sharing a slot, one tainted): no false warning.

**Open.**  nothing

## `tf_vreg`

- hash: dca93eab67
- status: draft
- report: taint-param-past-7.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes a vreg as temp/slot operand, TK_NONE if out of tracked range.

**Needs.**  ntemp/nvar/nparam cover the position

**Checked by.**  tf_encode: f->ntemp from the IR, nvar/nparam from tf_scan_vreg; params past TM_NPARAM are the open report

**Tried.**  none.

**Open.**  taint-param-past-7.md covers the dropped case.

## `tf_op`

- hash: dc85e6c40a
- status: draft
- report: taint-addr-of-pointer-local.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes an IR operand: imm, vreg (value, llocal, or address), frame object, or global.

**Needs.**  1. an address-of-variable operand is distinguished from a value
2. imm truncation harmless

**Checked by.**  1. NOTHING: line 729 returns TK_NONE for a non-lval stack-off vreg (known report)
2. line 718

**Tried.**  t2 etc. unaffected.

**Open.**  Known reports.

## `tf_scan_vreg`

- hash: ad46bef729
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Raises nvar/nparam to cover VREG.

**Needs.**  every vreg named is scanned (dest, src, inline records)

**Checked by.**  tf_encode 867-887

**Tried.**  none.

**Open.**  nothing

## `tf_call_id`

- hash: 5d0d43d879
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes a call's id (and arg index) from src2's immediate.

**Needs.**  op has src2 holding the encoding

**Checked by.**  line 759

**Tried.**  none.

**Open.**  nothing

## `tf_is_call`

- hash: cda6c727ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for FUNCCALLVAL/FUNCCALLVOID.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  nothing

**Open.**  nothing

## `tf_literal`

- hash: 3568408bf6
- status: draft
- report: scanf-writable-format-read-as-literal.md, taint-scanf-writable-format-read-as-literal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the section bytes a static global operand points to, as if a string literal.

**Needs.**  1. the symbol is immutable
2. offset inside the section

**Checked by.**  1. NOTHING (only VT_STATIC at 778)
2. lines 780-784

**Tried.**  t1: fmt[1]=c before scanf(fmt, buf) -> no warning at -O0 (judge o0). Reported as scanf-writable-format-read-as-literal.md.

**Open.**  none

## `scan_text_args`

- hash: 8c288fb73b
- status: draft
- report: scanf-writable-format-read-as-literal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Mask of scanf arguments filled with text by the literal format; all args from FIRST if not a literal.

**Needs.**  1. conversions counted exactly (%*, %%, %[, widths, modifiers, %n$)
2. the format is the one run

**Checked by.**  1. lines 804-836
2. NOTHING (see tf_literal)

**Tried.**  t9, t10: 15 formats with %*c, %[]%], %hhd, %2c, %%%[^%], %5ls, %p, suppressed: all right.

**Open.**  nothing

## `tl_none`

- hash: ec2e7b9bf6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the empty location (BK_NONE).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `tl_make`

- hash: 9efac16bb8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a location from base kind, id, offset and global.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `tl_valid`

- hash: b200b80a29
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the location names one object (not none, not multi).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `tl_join`

- hash: b8f7325124
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Joins b into *a (none is identity, different object gives MULTI, different offset gives min offset with lb) and returns whether *a changed.

**Needs.**  1. a->bk MULTI or b NONE stays unchanged.
2. Joined offsets keep the lower bound (min) and set lb.
3. Changed flag is exact so the fixpoint ends.

**Checked by.**  1. line 1145. 2. lines 1153-1154 (TF_OFF_ANY wins; lb set). 3. line 1156 compares every field.

**Tried.**  Not run beyond the judge's coverage; lines 1150 and 1153-1154 were not reached by my programs.

**Open.**  Whether a->lb differing with equal offsets joins to lb=1 (yes, line 1151) is intended.

## `tl_slot`

- hash: d4e920fed5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Location a slot variable holds if it is an alias of one object, else the slot itself as base.

**Needs.**  1. f->sl[s] is final (fixpoint done) when used.
2. s is below nvar+nparam.

**Checked by.**  1. tf_points_to runs before (taint.c: tf_points_to, called at 1727); unconverged after 16 rounds is not flagged. 2. callers pass op.id of a slot.

**Tried.**  NOTHING-free; the 16-round limit was not exercised.

**Open.**  A chain of more than 16 pointer copies in reverse order could leave sl/tl unfinished (a partial answer treated as final); not tried.

## `tl_of`

- hash: 6764036ea7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the object and offset an address operand denotes (none for an lval operand).

**Needs.**  1. lval operand yields none.
2. temps read f->tl (computed by tf_points_to).
3. frame/global offsets are copied as-is.

**Checked by.**  1. line 1171. 2. line 1176. 3. lines 1180, 1182.

**Tried.**  Known report taint-addr-of-pointer-local.md concerns the operand encoding, not this function.

**Open.**  TK_GLOBAL with op.id index into f->glob not checked for range.

## `tl_add`

- hash: bd5d9ddd29
- status: draft
- report: taint-negative-index.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds a constant (or index) to a location: constant moves the offset, variable index sets lb, variable subtraction forgets the offset.

**Needs.**  1. Constant add keeps the offset exact, overflow gives TF_OFF_ANY.
2. A variable index addition may be negative: the result must not claim to be at or after l.off.
3. A variable subtract gives unknown offset.

**Checked by.**  1. lines 1193-1194. 2. NOTHING (line 1199 sets lb=1 meaning from l.off on). 3. line 1197.

**Tried.**  out/neg1.c, neg2.c: p=buf+8; q=p+i with i=-8, tainted store through q, printf(buf): no warning at -O0 (host expectation: warning); control ctl1.c warns. ctl2.c (q=p-i, i=8: sub path, line 1197) warns at every level; ctl3.c (q=p+(i-8)) is missed like neg1.c (verification, Opus).

**Open.**  Whether an unsigned index type could be told apart in the IR.

## `tl_def`

- hash: 32d7abe969
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Address defined by a MOVE, ADD or SUB instruction, else none.

**Needs.**  1. ADD takes the pointer from either side.
2. Only +/- of pointers; other ops give none.
3. A pointer minus pointer (SUB of two addresses) must not be an address.

**Checked by.**  1. lines 1212-1216. 2. default line 1221. 3. line 1219 treats a-b as a pointer a moved by b with unknown offset; with b a pointer this is a difference, not an address (safe over-approximation of base but wrong kind).

**Tried.**  Not run for the ptr-ptr case.

**Open.**  The result of ptr-ptr is an integer yet gets a base location; only matters if it is later used as an address.

## `tf_points_to`

- hash: acac445422
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes, to a fixpoint (max 16 rounds), the location each temp and slot holds.

**Needs.**  1. A slot is an alias only when every assignment is an address in one object.
2. Calls writing a slot make it MULTI.
3. Parameters are MULTI.
4. Fixpoint reached within 16 rounds.

**Checked by.**  1. lines 1251-1258. 2. line 1240. 3. line 1230. 4. line 1231 bounds the loop but nothing handles non-convergence.

**Tried.**  Did not construct a chain over 16 rounds.

**Open.**  Round limit exit leaves intermediate state as final; offsets only move to min/ANY so convergence is expected quickly.

## `tl_exact`

- hash: e122d88129
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the offset is known and has no lower-bound-only flag.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `same_base`

- hash: 1937654fe2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when two locations name the same object (kind, id, global).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `loc_find`

- hash: f7c063002d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds (or creates) the tracked-location slot of a base+offset for a kind; -1 when full or not creating.

**Needs.**  1. Kinds are matched; whole ignores offset.
2. Capacity checks before creating.
3. Stored lb is cleared; whole gets offset 0.

**Checked by.**  1. line 1302. 2. line 1304. 3. lines 1308-1310.

**Tried.**  nothing

**Open.**  Table overflow returns -1 and callers then drop taint (mem_write 1360 returns) which loses taint in big functions; same limit for slots in design, not probed.

## `loc_whole`

- hash: 4404e8ceed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Taint of the whole object of l (the slot mask for a slot base, else the whole record).

**Needs.**  1. Slot base reads cur[id].
2. Missing record is untainted.

**Checked by.**  1. line 1317. 2. line 1320.

**Tried.**  nothing

**Open.**  nothing

## `mem_read`

- hash: 99d01d0750
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Taint mask of reading at l (or from l on for a string): the whole-object mask plus matching stores and fills.

**Needs.**  1. Invalid location reads 0 (the caller falls back for unknown pointers).
2. A fill covers all offsets >= its start, a store only its own offset (string: all after).
3. An inexact l reads every fill and, via 1340, stores at or after l.off.

**Checked by.**  1. line 1328. 2. lines 1339-1340. 3. line 1339 (!exact takes all fills) and 1340; a store below l.off is not read for lb locations, which is only right if the index is non-negative (see tl_add).

**Tried.**  see tl_add program

**Open.**  Mixed-width overlapping stores (a store at off 2 vs a read of off 0 with 4 bytes) not tried.

## `mem_write`

- hash: 31027b5c00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records mask m at l: exact offset replaces a store (or ORs a fill), else a fill from the lower bound or the whole object.

**Needs.**  1. Exact store replaces earlier taint of that path.
2. Untainted write to an inexact place cannot clear anything.
3. Table full: taint is not dropped silently.

**Checked by.**  1. line 1357. 2. lines 1363-1364. 3. NOTHING for exact tainted store when loc_find returns -1: falls through to 1371-1374 as whole-object taint (over-approximation, safe).

**Tried.**  Table-full path reasoned, not run.

**Open.**  An exact untainted store with m=0 and no record leaves older whole-object taint in place (line 1360), which is a safe over-approximation.

## `tt_or`

- hash: 132ad64a17
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  ORs mask m into temp t's one whole-function mask and sets `changed` when it grew.
**Needs.**  none beyond the types (t < ntemp: tt has ntemp+1 bytes; callers pass TEMP ids).
**Checked by.**  trivial.
**Tried.**  Nothing.
**Open.**  nothing

## `op_val`

- hash: 6003a02430
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns operand's mask (temp: tt, slot: cur; lval: what is read through the address) and, for a non-lval, the object it points into.
**Needs.**
1. an lval of a TEMP of unknown origin reads the temp's own mask (pointer and pointee share).
2. a non-lval SLOT's mask is the variable's current mask (flow-sensitive), a TEMP's the flow-insensitive one.
3. a FRAME/GLOBAL non-lval has mask 0 itself (the object is reached through l).
**Checked by.**  1: line 1405-1406 (by design, conflated). 2: lines 1394-1397. 3: NOTHING needed, op_any adds mem_read of l.
**Tried.**  a1.c (param reassigned), a2.c, a3.c exercised the paths; no wrong mask found here (the wrong results come from summaries).
**Open.**  The lval-through-unknown-temp path (1405) was only reached indirectly.

## `op_any`

- hash: b736466898
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The operand's value mask OR the string-read of what it points to.
**Needs.**  none beyond the types (over-approximation by design).
**Checked by.**  trivial.
**Tried.**  a1-a3.
**Open.**  nothing

## `op_fill`

- hash: 88a2ca1f15
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks what OP points to as having m from offset off on (fill), or ORs m into a pointer-of-unknown-origin temp.
**Needs.**
1. op is a pointer value (non-lval); an lval operand (address of the variable) is skipped.
2. l.off + off does not overflow: checked, falls to TF_OFF_ANY.
3. the callee's summary entry describes memory, not a reassigned local.
**Checked by.**  1: line 1426 (the open report taint-addr-of-pointer-local lives here). 2: 1434. 3: NOTHING (at_exit's pw, see that card).
**Tried.**  a1.c shows op_fill executing a summary produced from a reassigned parameter.
**Open.**  lval operand skip is the known report.

## `slot_def`

- hash: 097b5d9e22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Strong update of slot s to m, and clears the member facts hung on slot s as a base.
**Needs.**  the new value is a new pointer, so old pointee facts are dropped (a strong update only fine when the slot is a plain variable, not a parameter whose pointee facts feed pw).
**Checked by.**  line 1446-1448 clears. For a parameter slot the clearing is also what keeps pw from seeing reassignment facts only partly (cur[slot] itself still exported by at_exit).
**Tried.**  Not separately.
**Open.**  whether clearing locs of a param slot loses the caller-visible writes made before reassignment (`p->x = t; p = q;`): not tried.

## `def`

- hash: ab27595aed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  A TEMP destination ORs m in; a SLOT destination is strongly redefined with m plus (for a derived address) what is read from l.
**Needs.**  temp: monotone OR is sound for a single mask; slot: strong update is right only for a whole-variable definition.
**Checked by.**  1453-1456; for temps by the flow-insensitive design.
**Tried.**  a1.c (slot defs through the call result).
**Open.**  nothing

## `tok_copy`

- hash: f479b655e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies a token's name into buf, trimming the unit-local disambiguator when linking.
**Needs.**  none beyond the types (tok range checked at 1464; n > 0 for snprintf/pstrcpy).
**Checked by.**  trivial.
**Tried.**  Nothing.
**Open.**  nothing

## `taint_report`

- hash: a416db0c25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits the warning (and a via note) once per (file, line, sink token), or hands it to link_report.
**Needs.**
1. one report per sink place (dedupe).
2. the warning text has the right names.
3. tu.said grows with doubling: count is a power-of-two test.
**Checked by.**  1: 1479-1481. 2: tok_copy. 3: 1482-1483 (nsaid power-of-two realloc).
**Tried.**  a1-a3 reported once each.
**Open.**  dedupe by (line, tok) hides a second distinct sink of the same name on one line: not tried.

## `sink_hit`

- hash: 5c8bda6949
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  A format argument with mask m: reports when it holds the source bit, and in the final pass records the first sink per parameter in the summary.
**Needs.**
1. TM_SRC && report: warn. 2. param bits: summary records only on the final pass. 3. j < TM_NPARAM.
**Checked by.**  1512, 1514, 1516.
**Tried.**  a1-a3 (the param-sink paths 1519-1522 not reached).
**Open.**  1519-1522 not reached.

## `sum_map`

- hash: f46abe7dbe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Translates a callee mask into caller terms: source bit stays, parameter bit j becomes the argument's mask.
**Needs.**  argm has nargs valid entries (j < nargs).
**Checked by.**  1530. A param bit past nargs (fewer args than the callee reads, unprototyped) is dropped: safe loss.
**Tried.**  Not separately.
**Open.**  nothing

## `apply_sum`

- hash: c6ef363a5d
- status: draft
- report: taint-param-reassign-leaks-to-caller.md, taint-callee-overwrite-does-not-kill-caller-fact.md, taint-param-past-7.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies a callee summary at a call: fills pointer args, forwards sinks, writes globals, returns the mapped result mask.
**Needs.**
1. the summary only describes what the callee did through its parameters/globals.
2. nargs clamped to TF_MAX_ARGS (argm size).
3. params >= TM_NPARAM are untracked.
**Checked by.**  1: NOTHING in this function; the summary comes from at_exit (bug taint-param-reassign-leaks-to-caller). 2: 1541. 3: known report. A clean store by the callee: NOTHING (entries with mask 0 are skipped at 1552-1554, and at_exit/sum_ent never make them).
**Tried.**  a1.c: a callee that only reassigns its parameter fills the caller's buffer (new bug). a2.c/a3.c (judge o0): summaries carry no kills (a field or global set tainted by one callee and overwritten with a clean value by another stays tainted, while the same two stores inline give no warning): false warning, filed as taint-callee-overwrite-does-not-kill-caller-fact.md (verification).
**Open.**  nothing

## `do_call`

- hash: 4c8ddc2efe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes each argument's mask, then applies the noted-function rules, the callee's summary, or the join over address-taken functions of the call's shape, and defines the result.
**Needs.**
1. nargs <= TF_MAX_ARGS: argm is 32 bytes. Direct calls cap at 32 (line 925); inline expansions at TM_NPARAM (taint_inl nparams from taint_pend, index < 7).
2. fmt_idx within args.
3. an inline expansion's result goes to its ret slot; the result of a normal call to d.
**Checked by.**  1: taint.c:922, 211-216 (builder), not here. 2: 1577. 3: 1604-1611.
**Tried.**  Read the callers' builder for the 32-arg overflow: none.
**Open.**  inline-expansion ret ORed (1608) into cur without kill: a variable reused for two inlines accumulates; not tried.

## `sum_ent`

- hash: 2d2ca0dbcb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds mask m to the summary entry for (param, global, off, fill), or when full, folds a parameter's entry into whole-object pw.
**Needs.**  when the table is full a global entry (param < 0) is dropped silently.
**Checked by.**  1629-1630 for params. NOTHING for globals past TS_MAX_ENT: a tainted global written by a function with more than 16 entries is lost (documented as "more fall back to whole objects" but only params do).
**Tried.**  Not tried (needs 17 distinct member offsets plus a global).
**Open.**  17 entries with a global: a missing warning, not run.

## `at_exit`

- hash: 0d9fc1acff
- status: draft
- report: taint-param-reassign-leaks-to-caller.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At a return, folds the parameters' final masks and the written member facts of parameters and globals into the summary.
**Needs.**
1. the parameter slot's mask at exit describes what the parameter points to, not the local variable's own later value.
**Checked by.**  1: NOTHING (line 1638 reads the variable's value).
**Tried.**  a1.c: `void f(char *p){ p = src(); }` then `f(buf); printf(buf);` gives a false warning at every level (judge o0).
**Open.**  nothing

## `walk_ins`

- hash: f6a1897354
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Transfer function of one instruction: DEF propagates masks and addresses, STORE writes memory (or the temp), CALL goes to do_call, RET records the result mask.
**Needs.**
1. a store through an address with no valid location taints only a temp pointer.
2. the stored value includes what it points to (op_any).
3. other ops (e.g. a struct-copy) are not followed.
**Checked by.**  1: 1675-1678. 2: 1674. 3: documented, NOTHING.
**Tried.**  a1-a3 walked it; paths 1677-1678 not reached.
**Open.**  1677-1678 not reached.

## `walk_inl`

- hash: b156bf5e12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies each inline expansion (from *x on) whose end position is i: runs do_call for it, and skips ones that ended before i.

**Needs.**  1. f->inl is sorted by pos, so the scan from *x is monotone.
2. *x starts at the first expansion with pos >= the block's start (inl_first), so earlier ones are not applied twice or out of block.
3. An expansion ending at the block end is applied at the next block start; ending at n is applied by the last block (caller line 1775).
4. The state c->cur at i is the right one for the expansion's args/ret.

**Checked by.**  1. tf_encode lines 989-994 (insertion sort by pos).
2. taint.c: tf_run line 1769 (inl_first).
3. tf_run 1775-1776 for pos == n; pos == bend[b] by the walk_inl call at the next block's first i.
4. NOTHING for the exact point; args are read at the end of the expansion (over-approximate at join points, not shown wrong).

**Tried.**  p1,p4,p6 (inline returning an argv-derived value, branch in the body, in a loop): same at all levels. p2 (inline filling a buffer): same.

**Open.**  A pos == n expansion in a block that is unreached; an expansion ending at a block start whose predecessor edges differ.

## `inl_first`

- hash: f646aa4430
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary search: index in f->inl of the first expansion with pos >= pos.

**Needs.**  1. f->inl sorted by pos ascending.

**Checked by.**  1. tf_encode lines 989-994.

**Tried.**  none: sorted by construction

**Open.**  nothing

## `tcc_ir_taint_check`

- hash: a2bac1521d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes the function's raw IR, marks the unit as having a source, frees the IR's taint records, and queues it for the unit solve (or checks it at once past the byte budget).

**Needs.**  1. The encoding is queued only when it exists.
2. has_source is set before the budget branch so an over-budget function is still checked.
3. Past the budget, summaries of later functions are not known.

**Checked by.**  1. line 1838.
2. lines 1835-1836 precede the budget test 1840.
3. NOTHING: comment says it is checked with the summaries known so far.

**Tried.**  Not attacked: needs TU_MAX_BYTES of IR.

**Open.**  Over-budget function sees incomplete summaries (a documented approximation); not tried.

## `tu_solve`

- hash: a60c15fa14
- status: draft
- report: taint-solve-round-cap.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes summaries to a fixpoint over the unit's functions in file/line order, then runs the report pass.

**Needs.**  1. Fixpoint reached before the reports are made.
2. Order by file rank then line.
3. Change detection sees every summary growth.

**Checked by.**  1. NOTHING: `round < 64` (line 1882) stops iteration without convergence and without widening.
2. lines 1864-1881.
3. line 1891 compares the summary with memcmp before/after.

**Tried.**  p5 (chain of 71 functions, callers first): o0, no warning at -O0 (reported at -O1/-O2/-Os); p8 (chain of 101): o0, no warning at any level; p7 (chain of 31): reported.

**Open.**  Whether TaintSum contains padding or pointers making memcmp spurious (only extra rounds).

## `tcc_ir_taint_unit_end`

- hash: d37c36949f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finishes the unit: solve when a source exists, export records, free.

**Needs.**  1. Solve only if has_source.
2. Unit freed on all paths.

**Checked by.**  1. line 1913.
2. lines 1909, 1917.

**Tried.**  none

**Open.**  nothing

## `tb_put`

- hash: 67dbee557a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends n bytes to a growing buffer (doubling, at least b->n+n).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing

**Open.**  nothing

## `tb_u`

- hash: b5a0bcb0cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a uint32 as a 7-bit varint.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing

**Open.**  nothing

## `tb_s`

- hash: aace201b84
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a zigzag-encoded int32.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing

**Open.**  nothing

## `tb_str`

- hash: 45f36d9728
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Interns a string (NULL as empty) in the buffer's string table and returns its id.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing

**Open.**  nothing

## `tb_fn`

- hash: 9196956631
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Interns a function's name, with a \x01 suffix for a static one, into the buffer; the empty name for tok 0.

**Needs.**  1. The name fits buf (300): snprintf truncates safely.

**Checked by.**  1. snprintf bound at line 1993.

**Tried.**  none beyond the types

**Open.**  A name longer than 299 bytes is truncated, so two long names with the same prefix would merge in the cross-unit records (a link-time false report/miss); not tried.

## `tb_op`

- hash: 88b4c4b941
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes an operand's kind/lval/flags and optional id/off, temp ids as deltas from the last temp.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing

**Open.**  nothing

## `tcc_taint_link_add`

- hash: 368062436d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Appends data to s1->taint_link by realloc.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework (Opus, 2026-12-10): out/l1.c (`// flags: -Wtainted-format`, built and linked by tcc in one step, as the judge does) ran 5 of 5 lines through tcc_ir_taint_unit_end (taint.c:2148, not TCC_OUTPUT_OBJ): same at every level. The old reason ("the judge compiles with -c") was wrong for run builds.

**Open.**  nothing

## `tcc_taint_link_free`

- hash: 8fd370f7fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Frees the link records and resets them.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework (Opus, 2026-12-10): out/l1.c (`// flags: -Wtainted-format`, linked by tcc) ran 5 of 5 lines from tcc_taint_link_check: same.

**Open.**  nothing

## `rd_u`

- hash: f3d63f2fa0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Reads a varint, flagging r->bad on running out.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework (Opus, 2026-12-10): out/l1.c (`// flags: -Wtainted-format`, linked by tcc, so tcc_taint_link_check reads the unit's records back) ran 9 of 11 lines (not 2191-2192, the truncated-record exit): same at every level.

**Open.**  The truncated varint (r->bad, 2191-2192) needs a corrupt or cut .tcc.taint record, which a compiler-written object does not have; not tried.

## `rd_s`

- hash: 79ea6980f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Reads a zigzag int32.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Rework (Opus, 2026-12-10): out/l1.c (`// flags: -Wtainted-format`, linked by tcc) ran 3 of 3 lines: same at every level.

**Open.**  nothing

## `tcc_ir_taint_active`

- hash: f48859ccde
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether -Wtainted-format is on, an IR exists and -w is not set.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `tcc_ir_taint_begin`

- hash: babf82e2d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Latches taint_on from tcc_ir_taint_active.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `tcc_ir_taint_note_call`

- hash: 93ff5af3b2
- status: draft
- report: taint-copy-lost-on-tcc-string-helper-redirect.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a call's taint facts by call_id: for a direct call, the attribute facts or the name-keyed taint_known row; for a pointer call, its shape.

**Needs.**
1. taint_calls has room for call_id.
2. A call inside an inline expansion is not noted (the expansion is noted as a whole).
3. fmt_idx is 1-based and 0 means none, as taint_known and the consumer (k->fmt_idx - 1) read it.
4. The name table applies only to declarations with no attributes of their own.
5. A direct callee is not also given a shape.
6. A call the front end redirects to a `__tcc_*` helper (strcpy, strncpy, stpcpy, strncat, memmove) keeps its copy row.

**Checked by.**
1. line 144-150: grows by call_id+16 and zeroes the new tail.
2. line 142: in_inline_expansion returns early; taint_inline_mark covers it.
3. lines 165-166 copy fmt_idx only for ATTR_FMT_PRINTF; table rows are 1-based (table comment).
4. line 168: all-zero attrs gate the table. A printf attribute stops the lookup, but the printf-family rows have no copy or scan fields, so nothing is lost. A scanf attribute leaves fmt_idx 0, so the table's scan row applies.
5. lines 152-157: the pointer path returns before the direct fields are set.
6. NOTHING: redirect_call_to_tcc_helper (call.c:582-589) copies only the -Wlifetime facts to the new call id, and the table at 168-182 knows only the C names (taint-copy-lost-on-tcc-string-helper-redirect.md).

**Tried.**  A user function named like a libc one (e.g. a static strcpy) takes the libc row: this only adds taint flow (a false warning at worst). Verifier: t2.c (fgets buffer through an inline body, a call through a pointer): same, 35 of 35 lines; t1.c (fgets buffer copied by memcpy, strcpy, strncpy, then a printf format): `o0`, only the memcpy copy warns; with -fno-builtin all three warn.

**Open.**  call_id reuse (the fields are not cleared on a second note); call.c:1598 gives each call a fresh id as far as read.

## `tcc_ir_taint_add_local`

- hash: 6443678b6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends (frame offset, size) of a frame local to taint_fobjs so the frame object is its own memory.

**Needs.**
1. The array has room for entry nb (two ints per entry).
2. size > 0 and fits an int.
3. sym->c is the frame offset of the object.

**Checked by.**
1. line 196-197: reallocs at nb = 0 and each power of two. nb=0 gives 8 ints, nb=1 gives 4 ints (entries 0 and 1), nb=2 gives 8, nb=4 gives 16: capacity is always at least nb+1 entries, checked by hand.
2. line 194 drops size <= 0; an object over 2 GiB is not a frame local.
3. symtab.c: sym_push, which calls it only for VT_LOCAL with vreg < 0.

**Tried.**  Nothing found; no program.

**Open.**  Whether the consumer needs the objects sorted or non-overlapping (not read).

## `tcc_ir_taint_inline_param`

- hash: 34f839358b
- status: draft
- report: taint-param-past-7.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the vreg or frame offset of inline parameter `index` in the file-static taint_pend, consumed by the next inline_mark(begin).

**Needs.**
1. Parameters arrive in order from 0 (index 0 resets the list).
2. Every parameter is tracked.
3. taint_pend is not shared by two expansions at once.

**Checked by.**
1. line 213-215: index 0 resets, and an out-of-order index is dropped.
2. NOTHING for index >= TM_NPARAM: line 215 drops it silently (known report).
3. call.c:2956 calls it only for the outermost expansion.

**Tried.**  Reproducing the report: not done, as instructed.

**Open.**  Whether an aborted expansion leaves a stale pend; the next index 0 resets it.

## `tcc_ir_taint_inline_mark`

- hash: c36b2b0e0a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Opens an inline-expansion record (callee, line, parameters from taint_pend) or closes the last open one with the end index and return vreg.

**Needs.**
1. The array has room for the new record.
2. Only the outermost expansion is marked.
3. The end closes the matching begin.
4. taint_pend.n is the number of parameters actually tracked.

**Checked by.**
1. line 227-228: realloc at nb = 0 and each power of two (4, then 2x): enough room.
2. call.c:3169 and 3227 require !saved_in_inline_expansion.
3. line 241 closes the last record only if still open. NOTHING closes a record whose expansion was abandoned: it stays end = -1.
4. line 234: nparams comes from pend, capped at TM_NPARAM (see inline_param).

**Tried.**  No program for point 3; the consumer's handling of end = -1 was not read.

**Open.**  Consumer of end = -1 records (tf_encode).

## `tcc_ir_taint_free`

- hash: 7a18cf1086
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the taint arrays and resets their counts and taint_sources.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `str_hash`

- hash: b7b6e68cbd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  FNV-1a hash of a string.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `strtab_id`

- hash: 625eae4ebd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the id (1 + index) of a string in an open-hash string table, adding it if new.

**Needs.**
1. Load factor stays at or below one half, so a probe ends.
2. After a rehash every old string is reachable.
3. The empty slot found by the probe is still valid after dynarray_add.

**Checked by.**
1. line 422: grows before the insert so 2*(n+1) <= cap; n rises by one, so one doubling is enough.
2. lines 427-432 re-insert all n entries.
3. dynarray_add does not touch *hash, so h stays valid (line 438).

**Tried.**  Nothing found; no program.

**Open.**  nothing

## `lk_id`

- hash: f46c127fe8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Interned id (1 + index) of a name in tu.names; 0 for the empty string.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `lk_str`

- hash: 101c83e6ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the interned string for an id, or the empty string when out of range.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `shape_intern`

- hash: d426ef5624
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Interns a shape string and tells whether it is an unprototyped "R ()" shape (flag in shape_open).

**Needs.**
1. shape_open stays parallel to shapes.
2. The open flag is true only for a bare "R ()" with no other parenthesis in R.

**Checked by.**
1. line 461-462: both arrays grow together.
2. line 465: len > 3, suffix " ()", no '(' before it.

**Tried.**  A truncated 512-byte signature (taint_shape) is deterministic for one type, so a pointer type still matches its functions; two different long types may merge, which only adds false matches.

**Open.**  nothing

## `taint_shape`

- hash: 4a49f4dfdf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the interned shape id of a function type's signature; 0 for no type.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  nothing

**Open.**  nothing

## `shape_match`

- hash: 103a099da3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether a call through a pointer of shape a may reach a function of shape b: equal, or one is the unprototyped form with the same result.

**Needs.**
1. Equal shapes match.
2. Shape 0 (no type) never matches.
3. Open vs prototyped: the same result type, with R a plain result.

**Checked by.**
1. line 489.
2. line 491.
3. lines 495-498: the prefix before '(' compares the result, and the closing ')' on the other side.

**Tried.**  Result types that contain '(' (a function-pointer result) are refused, which can miss a flow; no program was written for it.

**Open.**  nothing

## `taken_add`

- hash: 5bd03dd3cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds (token, shape) to tu.taken unless the token is there already.

**Needs.**
1. The array has room.
2. A token has only one shape.

**Checked by.**
1. line 507-508: grows at 0 and each power of two, 8 then 2x.
2. line 505: dedup by token only; a function has one type in a translation unit.

**Tried.**  Nothing found; no program.

**Open.**  nothing

## `tf_run`

- hash: 22c1a0a54e
- status: draft
- report: taint-param-past-7.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Runs intraprocedural forward taint dataflow over `TaintFn *f` to a fixed point (`c->final = 0`), then executes one exit/reporting pass (`c->final = 1`) and accumulates the function's `TaintSum` (`ret`, `pw`, `sinkp`, `ent`).

**Needs.**
1. `f != NULL` with valid `rpo` order and `nb * width <= TF_MAX_STATE` (or returns without allocation).
2. Entry state initializes only `j < TM_NPARAM` (7) parameters; parameters 8+ are never given entry tags (`taint-param-past-7.md`).
3. When `f->argv_slot >= 0`, `main`'s `argv` slot starts with `TM_SRC`.
4. Runs in two passes (`final = 0` fixpoint propagation along `bsucc`, then `final = 1` calling `at_exit` and reporting when `report != 0`) while incrementing `diag_noabort`.

**Checked by.**
1. taint.c:1726-1740 compute `f->tl`, `c->width`, and bail if `!f->nrpo || (size_t)nb * w > TF_MAX_STATE`.
2. NOTHING beyond `j < TM_NPARAM` loop bound at L1748-1749 (`taint-param-past-7.md`).
3. taint.c:1750-1751 check `f->argv_slot >= 0`.
4. taint.c:1754-1800 wrap fixed-point + reporting passes cleanly around `diag_noabort`, and L1822-1826 free all temporaries.

**Tried.** `probe.c` (`review_pipeline.py eval` same with `-Wtainted-format`): 73 of 77 lines of `tf_run` ran; not: 1738-1739, 1751, 1820.

**Open.** See open report `taint-param-past-7.md` for parameters >= 8.

## `tb_fun`

- hash: bccd48a7ab
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Serializes a compacted `TaintFn *f` (stripping `TI_NOP` instructions not referenced by calls while remapping block/call/inline indices) into binary buffer `TBuf *b`.

**Needs.**
1. Call positions referenced by `f->calls[i].pos` keep their `keep[]` slot so `map[pos]` maps every call accurately.
2. Bitfield packing fits encoded bounds: `op < 8`, `sub < 8` (`op | (sub << 3) | (line_changed << 6)`), and `taint_ret | (noted << 1)`.
3. Allocated temporary `map` and `keep` buffers are freed on return.

**Checked by.**
1. taint.c:2018-2028 mark non-NOP and call positions and build prefix-sum `map[0..f->n]`.
2. taint.c:2044,2075 pack op/sub/flags cleanly (verified matching `rd_fun` decode at L2289,2350).
3. taint.c:2087-2088 free `map` and `keep`.

**Tried.** `probe.c` (`review_pipeline.py eval` same with `-Wtainted-format`): 59 of 62 lines of `tb_fun` ran; not: 2022, 2049, 2086; also exercised via multi-TU `-c` + `-shared` link test.

**Open.** Nothing.

## `taint_export`

- hash: 8c66ae0a3e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.** Packages all serialized functions, local/suppressed sinks (`tu.said`), and address-taken symbols/shapes (`tu.taken`) into a `"TNT1"` record written to `.tcc.taint` (for `-c`) or queued into `tcc_taint_link_add` (for in-memory linking).

**Needs.**
1. Noted format calls suppressed in this TU (`!tcc_warning_shown_at(...)`) are added to `tu.said` alongside already-warned sinks so link-time checking never emits suppressed warnings, and `tu.nsaid` is restored before returning.
2. `.tcc.taint` section uses alignment 1 (`sec->sh_addralign = 1`) so `-r` relocatable object links concatenate `"TNT1"` sections without zero padding in the middle of headers.
3. Temporary buffers `out`, `body`, and `body.str` / `body.shash` are freed.

**Checked by.**
1. taint.c:2094,2099-2113,2131 save/restore `tu.nsaid` and filter via `tcc_warning_shown_at`.
2. taint.c:2144-2145 set `sh_addralign = 1`.
3. taint.c:2149-2152 free all temporary buffers.

**Tried.** `probe.c` (`review_pipeline.py eval` same with `-Wtainted-format`): 39 of 49 lines of `taint_export` ran; not: 2109-2112, 2121-2123, 2128-2129, 2148; link export path L2148 exercised via `armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`.

**Open.** Nothing.

## `rd_n`

- hash: 3d40402869
- status: draft
- report: taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Decodes an unsigned LEB128 count and marks `r->bad = 1` (returning 0) if it exceeds remaining payload bytes `r->end - r->p` or optional `limit >= 0`.

**Needs.**
1. Should only be used for counts backed by at least 1 byte per element in the remaining stream, not non-array table dimensions like `nvar`/`nfobj` (`taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`).

**Checked by.**
1. taint.c:2204-2209 enforce `n <= r->end - r->p` and `n <= limit`; caller `rd_fun` misuses it for table sizes (`taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`).

**Tried.** Exercised cross-TU `.tcc.taint` deserialization cleanly with `armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib` (`eval` runs single-TU so did not run link deserializer).

**Open.** See `taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`.

## `rd_idx`

- hash: cb6fec0907
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Decodes an unsigned index and sets `r->bad = 1` (returning 0) when `v >= (uint32_t)n`.

**Needs.**
1. `n >= 0` (so `(uint32_t)n` comparison rejects negative or >= n values safely).

**Checked by.**
1. taint.c:2215-2219 check `v >= (uint32_t)n`; callers pass non-negative table sizes (+1 for optional 0-sentinel names).

**Tried.** Exercised via cross-TU link (`armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`); did not run under single-TU `eval`.

**Open.** Nothing.

## `rd_name`

- hash: 79c62f0284
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Reads a 1-based string-table index via `rd_idx(r, r->nstr + 1)` and returns the interned linker string ID `r->sid[i - 1]` or 0.

**Needs.**
1. `r->sid` has `r->nstr` populated entries and `r->nstr >= 0`.

**Checked by.**
1. taint.c:2228-2229 bound `i <= r->nstr` and guard `i ? r->sid[i - 1] : 0`.

**Tried.** Exercised via cross-TU link (`armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`); did not run under single-TU `eval`.

**Open.** Nothing.

## `rd_op`

- hash: c4290eb27e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Decodes one serialized `TOp` (decoding `kind`, `lval`, optional `id`/`off`, and delta `TK_TEMP` id using `*last`) and validates index bounds against `f` (setting `r->bad` on overflow/invalid kind).

**Needs.**
1. Every `TOpKind` has explicit bounds validation (`TK_TEMP < ntemp`, `TK_SLOT < nvar + nparam`, `TK_FRAME <= nfobj`, `TK_GLOBAL < nglob`), rejecting unknown kinds.

**Checked by.**
1. taint.c:2235-2260 validate all 5 valid `kind` values and set `r->bad = 1` in `default`.

**Tried.** Exercised via cross-TU link (`armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`); did not run under single-TU `eval`.

**Open.** Nothing.

## `rd_fun`

- hash: bd8f6ad6c0
- status: draft
- report: taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md
- by: Antigravity, 2026-12-15
- kind: rewrites

**Says.** Deserializes one `TaintFn` (globals, instructions, blocks, RPO order, calls, args, inline sites) from `TRd *r`, validating indices and setting `r->bad = 1` on malformed/out-of-range fields.

**Needs.**
1. Reads `nvar`, `nparam`, `ntemp`, `nfobj` via bounded unsigned decode rather than `rd_n` against remaining bytes (`taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`).
2. Checks block spans (`bstart <= n`, `len <= n - bstart`), successor indices (`< nb`), RPO indices (`< nb`), call arg slices (`arg0 + nargs <= nargs`), call pos (`[-1, n]`), and inline call indices (`< ncalls`, `pos >= 0`).
3. On early error return (`r->bad`), `tf_free` handles partially zeroed arrays safely.

**Checked by.**
1. NOTHING: L2272-2273 pass table sizes to `rd_n` (`taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`).
2. taint.c:2276,2291,2308,2321,2334,2354,2366 validate all decoded ranges.
3. taint.c:2266 `tcc_mallocz` zeroes `TaintFn` before checking header bounds at L2276.

**Tried.** Exercised via cross-TU link (`armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`); did not run under single-TU `eval`.

**Open.** See `taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`.

## `rd_unit`

- hash: 28c80de90a
- status: draft
- report: taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Reads one unit's `"TNT1"` string table (disambiguating static `\x01` names by unit index), deserializes functions up to the `4 * TU_MAX_BYTES` memory budget, and appends its `tu.said` and `tu.taken` records.

**Needs.**
1. Ensures every string-table entry is NUL-terminated within `[r->p, r->end)` via `memchr`.
2. Frees `r->sid` cleanly on exit and frees functions rejected by `r->bad` or `TU_MAX_BYTES` budget (`tf_free`).
3. If `rd_fun` sets `r->bad` spuriously (e.g. `taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`), the rest of the unit is skipped cleanly rather than crashing.

**Checked by.**
1. taint.c:2380-2385 check `memchr(..., 0, r->end - r->p)` and set `r->bad = 1`.
2. taint.c:2409-2412,2434 call `tf_free(f)` and `tcc_free(r->sid)`.
3. taint.c:2403,2420,2429 stop loops on `!r->bad`.

**Tried.** Exercised via cross-TU link (`armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`); did not run under single-TU `eval`.

**Open.** See `taint-rd-fun-drops-tail-when-nfobj-exceeds-bytes.md`.

## `tcc_taint_link_check`

- hash: ad400773ab
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Parses concatenated `"TNT1"` blobs from `s1->taint_link` across linked objects (skipping NUL alignment padding and breaking on unknown headers or truncated lengths), runs `tu_solve` if any source exists, and frees all link taint state.

**Needs.**
1. Skips NUL padding bytes (`!*p`) between `.tcc.taint` contributions, validates 8-byte `"TNT1"` header and `len <= (end - p) - 8`.
2. Always calls `tcc_ir_taint_unit_free()` and `tcc_taint_link_free(s1)` even if no sources exist.

**Checked by.**
1. taint.c:2451-2460 validate zero-padding, `"TNT1"`, and length before `rd_unit`.
2. taint.c:2466-2469 conditionally run `tu_solve()` and unconditionally clean up.

**Tried.** Exercised via cross-TU links (`getenv_a.o + getenv_b.o`, `tattr_a.o + tattr_b.o` with `armv8m-tcc -ccompat -Wtainted-format -shared -nostdlib`); did not run under single-TU `eval`.

**Open.** Nothing.

## `link_report`

- hash: 15d328fdf9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.** Emits a link-time `-Wtainted-format` warning at `(file, line)` and attaches a note pointing to the cross-TU call in `c->f` (either `via`/`indirect` call, or the latest call before `line` to another unit whose summary has `TM_SRC`).

**Needs.**
1. Saves/restores `s1->diag_link_file` and calls `tcc_enter_state(s1)` before each diagnostic emit because warnings/notes consume state.
2. When `!via`, filters `calls[i]` to non-noted calls at or above `line` belonging to another unit (`s->unit != f->unit`) carrying `TM_SRC`.

**Checked by.**
1. taint.c:2479-2495,2525 save/restore `diag_link_file` and call `tcc_enter_state(s1)` before warning and notes.
2. taint.c:2502-2517 check `!k->noted`, `k->line <= line`, `(tu_sum != NULL && s->unit != f->unit)`, and `m & TM_SRC`.

**Tried.** Exercised via cross-TU link (`getenv_a.o + getenv_b.o`, `tattr_a.o + tattr_b.o`): emitted expected warning at sink line 2 and note at `call_sink` call line in `main`; did not run under single-TU `eval`.

**Open.** Nothing.
