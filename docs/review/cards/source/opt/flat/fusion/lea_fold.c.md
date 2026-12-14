# source/opt/flat/fusion/lea_fold.c

## `tcc_ir_opt_lea_fold`

- hash: 73a81df24a
- status: draft
- report: lea-fold-ternary-second-arm-use-reached-from-first.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces `T = &StackLoc[K]` (LEA/ASSIGN, optionally followed by `T2 = T + #imm`) plus its single deref consumer by a direct `StackLoc[K+imm]` operand (or LOAD_INDEXED with imm index by a LOAD), and NOPs the LEA and the ADD.

**Needs.**
1. The LEA source is a plain, non-lval, non-vreg-backed, non-llocal Addr[StackLoc] with a fixed offset.
2. The LEA dest is a TEMP, and it is the only definition of that temp reaching the consumer (no other path defines or enters the use with a different value).
3. T has exactly one use, counting STORE-dest base uses and stopping at a redefinition.
4. The use lies on the straight line after the LEA: no control-flow entry or exit between LEA and use.
5. With an ADD interposer: ADD is `T + imm32` with T not deref'd, and the ADD result has exactly one use, which is the consumer.
6. The consumer derefs the folded vreg (src1/src2 lval, not a STORE dest); width/sign/volatile/complex/long-double marks copied from the consumer.
7. Struct operands: lea_src is STRUCT and the folded offset fits int16 aux_data.
8. LOAD_INDEXED fold: scale 0, index IMM32, base is the folded vreg, dest not STRUCT; the offset sum does not overflow.
9. The slot is not otherwise needed as address-taken (aliases after removing the LEA).

**Checked by.**
1. lines 236-249.
2. lines 251-254 only check the dest is a TEMP; the other-definition case is NOTHING (line 295 stops the scan at a redefinition after the LEA, definitions before/at other arms are never looked at).
3. lines 260-301.
4. lines 315-320 only count JUMP/JUMPIF instructions strictly between; branch targets (join labels, `goto *p`, switch entries) are not looked at: NOTHING for entries.
5. lines 352-410.
6. lines 459-475, 514-526, find_deref_use_operand.
7. lines 531-546.
8. lines 476-479; no overflow check on `base_offset + add_offset + idx` (int32 sum, small in practice).
9. lines 219-223 comment only for ADD roots; real LEA roots rely on later passes (not verified).

**Tried.**
- 2 and 4: `(c ? a : b)[2]` with two local arrays (out/t2.c, t1.c g): HIT, wrong value at -O1/-O2/-Os; report above. `*(c ? &a : &b)` and `int *p = c ? &a : &b; *p` were "same" (the pointer goes through a variable or a different shape, not folded).
- 8: not attacked (index offsets are small in real programs).
- Only 3 programs judged; labels from `goto *p` / switch not tried.

**Open.**
- Entry via computed goto / asm goto / switch table between LEA and use (4) not attacked.
- Condition 9 (alias info after dropping the LEA) not examined.
- Offset overflow in 8 not attacked; later passes that need the LEA were not read.

## `lf_temp_pos`

- hash: e5836eb4db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a vreg to its TEMP position, or -1 if not a plain TEMP or out of range.

**Needs.**  1. vr is a canonical TEMP encoding (no extra bits).
2. result < npos.

**Checked by.**  1. line 65-68 (re-encode comparison).
2. line 68.

**Tried.**  none needed (answer -1 is conservative for callers). out/c.c (Opus verification): same, 6 of 7 lines ran.

**Open.**  nothing

## `lf_insn_temps`

- hash: 3c1da13ce2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Lists the distinct TEMP positions named by src1/src2/dest of q.

**Needs.**  1. Same operand set as the callers' later scans (has_src1/2/dest).
2. out has room for 3.
3. duplicates removed.

**Checked by.**  1. lines 79-84 use the same cfg flags as lea_fold.c lines 269-290.
2. m<=3 by dedup over 3 slots.
3. lines 90-94.

**Tried.**  none. out/c.c (Opus verification): same, 20 of 20 lines ran.

**Open.**  Operand vregs not reachable through cfg flags (implicit uses) are not listed; not examined.

## `lf_occ_build`

- hash: c063622727
- status: draft
- report: licm-field-ptr-hoists-over-pointer-change.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a per-TEMP-position sorted occurrence list and a prefix count of JUMP/JUMPIF.

**Needs.**  1. npos bounds every position seen by lf_insn_temps.
2. Two passes count and fill identically.
3. jumps[k] counts jumps before k.
4. Index goes stale as the pass rewrites operands.

**Checked by.**  1. lines 101-115.
2. both passes call lf_insn_temps with same npos.
3. line 124 (NOP is never a jump).
4. NOTHING for new uses; rewrites only remove temp uses, so stale entries are extra, conservative.

**Tried.**  Program out/a.c (loops, ternary, two LEAs) judged: hit, but it is licm_field_ptr's (disabling lea_fold keeps the hit, disabling licm_field_ptr removes it); not this group. Opus verification: confirmed (-fno-lea-fold keeps a.c wrong, TCC_DISABLE_PASS=ssa:licm_field_ptr fixes it at -O1/-O2/-Os); reduced to out/b.c (hit), filed as licm-field-ptr-select-pointer-hoisted-before-def.md, a second way of licm-field-ptr-hoists-over-pointer-change.md. out/c.c: same, 37 of 40 lines ran.

**Open.**  Whether any fold adds a new use of a TEMP after build.

## `lf_occ_free`

- hash: fa09c26841
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the three arrays of an LfOcc.

**Needs.**  1. Called once after a successful build.

**Checked by.**  lea_fold.c: tcc_ir_opt_lea_fold line 596; early return at n==0 is before build.

**Tried.**  none. out/c.c (Opus verification): same, 5 of 5 lines ran.

**Open.**  nothing

## `lf_cursor_init`

- hash: 3aa035ae1a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Positions a cursor on the first occurrence of vr after index `after`, or on every later index if vr is not a tracked TEMP.

**Needs.**  1. binary search over sorted idx.
2. untracked vr falls back to scanning all indices after `after` (conservative).

**Checked by.**  1. idx filled in ascending i (line 136-144).
2. lines 166-171.

**Tried.**  none. out/c.c (Opus verification): same, 12 of 16 lines ran.

**Open.**  nothing

## `lf_cursor_next`

- hash: 32027aa708
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the next index of the cursor or -1.

**Needs.**  1. p/end or k/n consistent with init.

**Checked by.**  lf_cursor_init sets both modes.

**Tried.**  none. out/c.c (Opus verification): same, 3 of 4 lines ran.

**Open.**  nothing

## `lf_jump_between`

- hash: 2eb13d9104
- status: draft
- report: lea-fold-ternary-second-arm-use-reached-from-first.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when a JUMP/JUMPIF has index strictly between a and b.

**Needs.**  1. jumps has n+1 entries so b<=n is valid.
2. Only jumps are seen, not jump targets or computed-goto/asm-goto entries.

**Checked by.**  1. line 118/124.
2. NOTHING (known class hidden-entry; the ternary case is open report).

**Tried.**  Only the one program above; no hidden-entry program written (a label entry skipping the LEA leaves the temp undefined, so a valid difference needs the ternary pattern, already reported). out/c.c (Opus verification, a goto over straight-line code with LEAs): same, 2 of 2 lines ran.

**Open.**  Computed goto/asm goto entry between LEA and use not exercised.
