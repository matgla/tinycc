# source/ir/frame_dfe.c

## `tcc_ir_frame_dead_bytes`

- hash: 7599b41735
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: rewrites

**Says.**  On the final flat IR, just before the register allocator: NOPs the stores, copy/fill/image writes and copy calls whose frame bytes no instruction reads, shrinks such copies to their live bytes or replaces them by word moves / constant stores, moves a temporary's writes onto the destination of the copy that reads only them, cuts the frame records of the remaining objects into pieces, and (first, even for a function that is not eligible) drops stores of TEMPs no instruction defines; returns the number of changes, `*inserted` the instructions inserted.

**Needs.**
1. A frame byte is dropped only if no instruction can read it: every read of a non-escaped object is recorded (direct operand, `*T` through a followed TEMP, indexed through T with a constant index, a by-value struct argument to the end of the object, a copy source byte whose destination byte is live).
2. Every way of reaching an object's bytes that is not followed escapes the object: address to a call that is not a copy/fill helper or a struct-result buffer, a non-constant index, post-increment, an address TEMP defined by something other than `&obj`, `T`, `T ± imm` of a followed TEMP, a TEMP with two definitions, a VAR (non-TEMP) register holding the address, `llocal`, volatile access, inline asm frame reference.
3. An escaped object keeps every write and has every byte live.
4. Objects that overlap, are bigger than DFE_MAX_SPAN, lie at non-negative offsets or overlap `func_vc` are escaped; the overlap marking reaches all members of a cluster, not only neighbours.
5. An access range that leaves its object escapes the neighbours it reaches; a copy/fill whose size is unknown, non-positive or too big, or runs past the object, escapes.
6. A copy/fill call becomes a copy-table entry only if its result is unused, the callee is memcpy/memmove/memset (or an `__aeabi_` variant), and the byte count is an immediate.
7. NOP'ing a copy or store loses nothing: result unused, volatile copies kept (`keep`), the use counts of the address TEMPs lowered so the later cleanup sees the truth.
8. A shrunk copy still writes every live byte: start moved by a multiple of 8 only when every address operand can move with it, the new size a multiple of the helper's unit and not past the old range, a small BLOCK_COPY left word aligned, a SYMREF source shifted by the same amount.
9. A copy replaced by word moves is the same copy: both sides 4-aligned, whole words, source and destination not overlapping, a non-frame source pointer not redefined and no memory write between its argument and the call, the call not a jump target.
10. A fill or image replaced by constant stores writes the same bytes: image bytes read from a defined, read-only, non-weak symbol without relocations over them; fill value an immediate; destination word aligned; only words inside the fill written.
11. Inserted instructions are well formed (fresh operands, own `orig_index`) and the caller rebuilds the CFG when `*inserted` is non-zero.
12. Forwarding (writes of S moved onto D, the copy of S into D dropped) is valid: S is written before the copy, by writes that cover exactly the copied range and nothing else reads S; the run from the first write to the copy is straight (no jump target inside, no block end); D is not named in that run and is not escaped; the move is a multiple of 4 (8 for an 8-aligned helper) and the new offsets fit the operand; at most one rewrite per object per round.
13. Liveness and the rewrite run on a scan of the IR as it is: after every mutation (rebase, undefined loads, forwarding) the IR is scanned again, and the loop never leaves right after a mutation.
14. The pass runs only on functions whose control it fully sees: -O > 0, no debug info, no bounds checking, frame not relaid, not variadic, no static chain / nested functions, no label address, no returns-twice call, no VLA or setjmp opcode; the pass switch.
15. Every call id is in range and every FUNCPARAMVAL comes before its call; otherwise nothing is rewritten (`ok`).
16. Pieces: every remaining reference (with the base offset of a pointer taken from the object) lies in one piece, pieces are 8-aligned ranges of the object, and only the gaps are left for relayout to drop.
17. An address TEMP is NOP'ed only when nothing reads it any more and its definition is an ASSIGN/LEA/ADD/SUB of an address (and the TEMP it came from loses that use).
18. `dfe_undef_stores` (run before the eligibility test, so also on ineligible functions): drops a STORE only when the TEMP it stores is referenced by nothing but the value operand of plain non-volatile stores, there is no inline asm, -O > 0.
19. `dfe_undef_loads`: drops a LOAD only when no access may have written its bytes, its result TEMP is single-defined and read by exactly one plain non-volatile store, the object is not escaped, there is no inline asm.
20. Return value is `changes + pieces + undef`; `*inserted` is 0 unless words were inserted.
21. No out-of-range index: TEMP index below `ntemp`, call id below `ncall`, arrays sized for the current instruction count, nothing inserted while indices are in use.

**Checked by.**
1. dfe_scan 576-613 (direct), 709-729 (indexed, constant index), 731-742 (`*T`), 606-613 (FUNCPARAMVAL to the end of the object), 774-790 (copies); liveness 811-836 to a fixpoint. Flow-insensitive, so no path argument is needed.
2. 376-386 then 430 (helper / sret / else escape); 714-718 (non-constant index); 735-738 (post-inc, indexed, llocal, non-VREG through T); 653-666 with 671 (unfollowed arithmetic leaves `tobj` -1) and 762 (its every read escapes); 625 (`d->tdef[t] == i`, else escape at 629) and 642 (two definitions are never followed); 621-627 (a non-TEMP destination of `x = &obj` escapes); 581 (llocal, volatile); 766-772 (asm frame refs).
3. 207-208 (no access recorded for an escaped object), 1158, 1186, 1513, 810.
4. 1825-1827; 1832-1834.
5. 201-205; 381-385; 590-594; 1736 clips.
6. 366-386 (`result_unused`, `dfe_helper`, immediate `n`).
7. 369-375; 411, 419, 781-786; 1203-1206, 1244-1247, 1459-1462.
8. 1212-1217 (by, movable addresses); 1219-1229 (unit); 1231-1237 (small BLOCK_COPY); 1255-1266 (symref and both operands).
9. 885-889 (whole words, jump target, alignment); 906-909 (no overlap); 913-927 (pointer not redefined, no write between).
10. 969-1001; 1020-1028; 1013, 1035-1044.
11. 1084-1091, 1093-1148; `regalloc_entry.c: tcc_ir_regalloc` 3507-3516 (rebuilds the CFG when inserted).
12. 1371-1372 (escaped, used, aligned); 1376-1400 (S: only writes, all before the copy, `first`); 1407-1425 (coverage); 1431-1445 (straight run, D not named); 1403-1404, 1417-1420 (delta, unit, offsets); 1366, 1464 (one per round).
13. 1913-1931 (`round--; continue` after rebase and after undefined loads), 1935-1937 (break only on `!f` or at round 3, before any forward).
14. 323-345; 1806.
15. 1852-1871, 1878.
16. 1516-1550 (ranges with `base`, 8-aligned, clipped); 1584-1612. That relayout drops the gaps and places a piece on a multiple of its alignment: NOTHING in this file (it relies on the frame relayout pass).
17. 1948-1951; 1953-1957.
18. 1644-1645, 1653-1673 (every other reference puts the TEMP in `other`), 1683-1687. That "no defining instruction" really means the value is undefined and that dropping the store cannot change a defined value of the destination: NOTHING beyond that (the comment at 1635-1636 asserts it; it holds only through the destination holding an indeterminate value afterwards).
19. 1715, 1722-1738, 1767-1782.
20. 1802, 1961-1962, 1941, 1990.
21. 1666, 1755, 1855, 1864; 1838, 1841-1845, 1880-1891, 1895.

**Tried.**  (all in `out/`, all judged `same`; 40 programs generated, the budget)
- Reads through pointers with two definitions, with a variable offset, through a VAR address: twodef.c, ptroff.c, s6_varhome.c, fwd12.c -- stores to the arrays kept.
- Forwarding, straight run: fwd16.c is the only program in which a forward happened (memset into S, memcpy D<-S, opaque call, read `D.x[23]`); with a `goto` into the middle of the run (fwd17.c, s5_fwd_goto_mid.c: 0 forwarded, 3 shrunk), in a loop (fwd14.c, fwd18.c), with S from a struct-returning call (fwd15.c, u4_fwd_sret.c: 0 forwarded), as a chain S->T->D (s8_chain.c), S from an image (fwd11.c, fwd10.c), D read before the run (fwd1.c, fwd4.c): all correct.
- Shrunk and lowered copies/fills: memset_unal.c, image.c, s1_piece_align.c (double and long long pieces, lines 1962 ran), s10_img_shrink.c, fwd3.c, fwd5.c, fwd9.c, s7_sptr.c (copy from a pointer parameter).
- By-value struct argument read to the end (fwd_sret.c, s1 a2/h), memcpy result used (mcp_res.c), volatile member / volatile struct / memset on a volatile struct (u3_volatile.c: escaped at 583 and 717), byte and word stores into one union (s12_bytes.c), many operand kinds MAC/SELECT/shift/popcount into an array (s4_ops.c), escaped and overlapping objects, an object of 80000 bytes, two block-scoped arrays (u1_rebase_big.c), partially initialised struct temporaries copied (u2_undef.c, no `[DFE-UNDEF]` line printed).
- Never ran in any judged program: 1918-1919 (rebase of an indexed base; s3_rebase.c, u1_rebase_big.c did not reach it), 1928-1930 (undefined loads deleted), 1834 (overlap spread), 1829. `frame_undef` and the address-TEMP cleanup (1945-1957) ran only where the judge lists them as ran (fwd16.c, s1).

**Open.**
- Lines 1918-1919 and 1928-1930 were not executed by any program: `dfe_rebase_indexed` (shared pool operand of the redefined LEA, negative new index) and `dfe_undef_loads` (a load of bytes a callee or an image wrote in a way the access list does not show) are untested here.
- `dfe_undef_stores` runs before `dfe_eligible` (1805-1806), so it also rewrites functions with a VLA, setjmp or a nested function; its own guards are all that protects them. No C program was found in which a TEMP without a defining instruction holds a defined value.
- Whether frame relayout really drops the gap records and keeps each piece's alignment (Need 16) was not looked at; s1_piece_align.c is the only evidence.
- Forwarding was reached from C only through a memset; the store-built and image-built shapes are consumed by earlier passes (copy_fwd, sret_nrvo) before this pass sees them, so the `goto`/loop guards of 1431-1445 were exercised only on the memset shape.

## `dfe_off_fits`

- hash: 333918c000
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when frame operand `op` can be given the frame offset `off`: always for a non-STRUCT operand (offset in the full `u.imm32`), for a STRUCT operand only when `off` is in [-32768, 32767] (offset in the int16 `u.s.aux_data`).

**Needs.**
1. For a STRUCT operand, 1 only if `(int16_t)off == off`, the range `dfe_set_off` / `irop_get_stack_offset` really keep.
2. For a non-STRUCT operand the offset is kept in the full 32-bit `u.imm32`, by the same `btype` test that `dfe_set_off` and `irop_get_stack_offset` use, so 1 is right without a range test.
3. `off` is the offset `dfe_set_off` will store later: the same sum, in int, with no overflow.
4. Every place that moves a STRUCT operand's offset to a new value outside the old object asks first (or provably stays in range).
5. The set of operands asked about is the set that is then moved (no operand moved that was not asked, none moved twice with one question).

**Checked by.**
1. frame_dfe.c:236 (`off >= -32768 && off <= 32767`), the same bounds as the `int16_t` cast at 242 and tccir_operand.c:2096.
2. frame_dfe.c:236 tests `op.btype != IROP_BTYPE_STRUCT`; 242-244 and tccir_operand.c:2095-2097 use the same field test.
3. frame_dfe.c:511 + 516 (`off + lowest[t]` in both); frame_dfe.c:1419 + 1456 (`irop_get_stack_offset(op) + delta` in both).
4. frame_dfe.c:516 (asked, though the question is always yes: lowest > 0 and `off + lowest >= 0` is refused at 510) and 1419 (asked). NOTHING for 1260 and 1264 (`dfe_set_off(dp/sp, ... + by)` in dfe_rewrite): no call, only the argument that `by` >= 0 moves the operand up inside a frame object whose offsets are all < 0 (dfe_frame_off, line 229).
5. frame_dfe.c:1394 (a write without a pool operand sets `ok = 0`), 1415-1419 (the same accesses as the move loop at 1450-1456, DFE_CSRC skipped in both), dfe_temp_movable 850-853 (a TEMP carrying a moved address has one reader, so one copy owns the pool operand).

**Tried.**
- NOTHING (4, the two shrink sites): no program; found no way to reach a STRUCT write operand there, see Open.
- Image forwarding with S and D more than 32 KB apart in both directions, S written by a `memcpy` of an image (d2.c), by a compound-literal BLOCK_COPY (f2.c, f4.c, not judged, DFE said 1 forwarded), by a struct-returning call (g1-g4.c), a delta of +-70000 (i1.c, i2.c): "same", `dfe_off_fits` ran; the moved operands were `Addr[StackLoc[-164]]` -> `[-36332]` and so on, so they are not STRUCT-typed.
- Same shapes with the 32 KB pad between S and D replaced by a 6000-byte one, and with a 36000-byte volatile pad (a1-a4, b1, b2): the passes before DFE fold the copy away, or volatile accesses keep DFE from forwarding: "missed", 0 of 2 lines.
- Rebase of indexed accesses (h1.c, h2.c: a 296-byte object read and written at byte 288, small frame): "same", the function ran from `dfe_rebase_indexed`. In a frame past 32 KB (h3-h6.c, not judged) the front end names those words directly, the rebase is never reached ("missed").
- d3.c, d4.c: "unclean" (my own index past the 33000-byte array), not counted.

**Open.**
- No program made `dfe_off_fits` answer 0 for a STRUCT operand: the write operands DFE moves (sret `PARAM Addr[...]`, `memcpy` destination, `BLOCK_COPY` destination, the LEA source) came out non-STRUCT in every program (block_copy_init.c:289 makes the BLOCK_COPY destination INT32, address operands are pointer-typed). STRUCT-typed frame operands are lvalue accesses (`dfe_width` 0, kept as READ) and by-value arguments, never writers. So the STRUCT branch of the function is probably dead today and the "fits" answer is untested by the judge; the function is right but protects nothing that has been seen. If a later pass makes a STRUCT-typed address operand, 516 / 1419 are guarded and the shrink sites 1260 / 1264 are not (they only move up).
- The judge cannot tell which side of the `||` ran; line counts show only that the function was called (I used the instrumented compiler by hand with gcov: calls but no branch counts).
- `dfe_forward_images` moves operands by `delta` with no limit for non-STRUCT operands; tested up to +-70000, not beyond (the stack of the test machine).
- Not looked at: whether two accesses can share one pool operand (condition 5 rests on the one-reader test of dfe_temp_movable, 850).

## `dfe_insert_words`

- hash: 085196189b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Inserts, at each NOPed copy/fill/BLOCK_COPY that was planned for lowering, constant word STOREs or LOAD+STORE
word moves (through a frame word or `sptr+k`), and returns the number of instructions inserted.

**Needs.**
1. Each insertion leaves the not yet processed `at` indices valid.
2. Jumps and switch targets still name the same code, and no edge enters at `at` in a way that skips the new code.
3. No other index-keyed side data goes stale (computed goto, side tables by orig_index, frame scopes).
4. `sptr` holds at `at` the value the call received.
5. A LOAD through a vreg rebuilt by `irop_make_vreg` (flags dropped) reads `*(sptr+k)`, for any kind of vreg.
6. Word moves in order are equivalent to the copy: source and destination do not overlap.
7. Every word accessed is aligned.
8. No volatile access is changed.
9. The offsets in the new operands stay inside storage that survives the dead-store deletion and `dfe_split`.
10. The constant words equal the bytes the fill or image would have written, for every live byte.
11. Users of the CFG and vreg data are rebuilt after the insertion.

**Checked by.**
1. 1097, `dfe_lower_cmp` (descending `at`; one plan per copy, since a call has one `DfeCopy`).
2. `loop_detect.c: tcc_ir_insert_instructions_before` (retargets JUMP, JUMPIF, switch tables); entry at `at`:
   `frame_dfe.c: dfe_plan_words, dfe_plan_const` test `is_jump_target`. That the flag is current after earlier
   jump rewrites: NOTHING.
3. 1089 (fresh orig_index); `dfe_eligible` rejects label addresses and returns-twice calls; scopes:
   `tcc_ir_frame_scope_insert`. asm goto targets: NOTHING seen in the inserter.
4. `dfe_plan_words`: only ASSIGN/LEA/ADD/LOAD with another vreg as destination between the argument and the call.
5. `dfe_plan_words` requires a non-lval VREG-tag source; nothing about the vreg's kind or address-taken state: NOTHING.
6. `dfe_plan_words` overlap test for frame sources. For `sptr`: a destination whose address leaked is escaped
   (`dfe_scan`).
7. `dfe_plan_words` (`&3` tests, helper name ending 4/8); `dfe_plan_const` (words at multiples of 4).
8. `cp->keep` in `dfe_rewrite`; the source test in `dfe_plan_words`; 1077 and 1132 only mark what those proved.
9. The `dfe_add` reads at the end of both planners feed `dfe_split`. Liveness is not recomputed; only dead bytes of a
   moved word can have lost their stores.
10. `dfe_plan_const`, `dfe_image_bytes` (read-only, non-weak, no relocation).
11. `regalloc_entry.c` (about line 3504): CFG rebuilt when `inserted`; intervals are built later.

**Tried.**  All judged "same" (p1-p7 in out/); together they ran 40 of the 41 lines (line 1135 never ran in the 2026-12-07 re-judge).
- 2: goto into a loop body past a struct copy, goto past a memset, switch arms, ternary arms, a label before the copy.
- 3: asm goto around lowered copies (not checked in the IR that the asm goto kept its edge through the pass).
- 5: pointer as 5th parameter, address-taken parameter rewritten by a callee or through `**`, global pointer, call
  result, high register pressure, offsets up to 5600 bytes.

**Open.**  No program made `is_jump_target` stale on a BLOCK_COPY or a call. The planners and `dfe_split` were read only
as far as the conditions above need; the rest of the file was not reviewed.

## `dfe_rewrite`

- hash: cecc3256f5
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Deletes stores, copies and fills whose destination bytes are all dead, and replaces or shrinks partly dead
copies and fills (word moves, constant stores, or a smaller range with moved addresses).

**Needs.**
1. Liveness covers every byte any instruction may read through the object.
2. A deleted store or copy has no effect besides writing dead bytes (volatile destination or source, used result).
3. A deleted store's value operand and a deleted call's arguments carry no volatile read.
4. `tuses` is decremented only for reads that disappear, so "one reader" stays true.
5. The shrunk range contains every live destination byte and stays inside the original range.
6. An address is moved only when nothing else reads it; destination and source move by the same amount.
7. Moved start and new size keep the alignment promised by the helper name.
8. A shrunk inline BLOCK_COPY (< 64 bytes) has word-aligned source and destination addresses.
9. BLOCK_COPY codegen handles the new size, including a 1..3 byte tail.
10. A moved frame offset or symref index fits its operand; a failed move leaves the copy unchanged.
11. Rewriting a pool operand (address, count) changes only this instruction.
12. A lowered copy reads the same source values at the call's position, with no overlap, volatile or jump entry.
13. Constant lowering uses the bytes the fill or image would have written.

**Checked by.**
1. frame_dfe.c: dfe_scan, dfe_liveness (not reviewed line by line); 1162, 1190.
2. 1158, 1186; frame_dfe.c: dfe_scan (volatile escapes), dfe_addr_param (`keep`, unused result).
3. NOTHING (1177 and 1199-1202 drop operands without testing them; presumably the front end loads volatiles into a
   TEMP first).
4. 1171-1175, 1203-1206, 1244-1247.
5. 1190-1196, 1212, 1227-1229.
6. 1214-1217, 1261-1265; dfe_temp_movable 852.
7. 1212, 1219-1229.
8. 1231-1237 tests addend and destination offset only; the symbol's own alignment: NOTHING (report; the fault is
   already present before this function, in str_strcpy.c: strcpy_prepare).
9. arm-thumb-call.c: tcc_gen_machine_block_copy_mop (tail bytes).
10. 1255-1256, dfe_shift_symref 866; frame offsets only move toward zero inside the object.
11. NOTHING (assumes no two instructions share a pool slot).
12. dfe_plan_words 885-929.
13. dfe_plan_const 1025-1047, dfe_image_bytes 972-998.

**Tried.**
3. `t[5] = gv`, `= *volatile_ptr`, `memset(b, gc, 80)` with a dead destination: the volatile loads stayed in the code
   (v.c, v2.c), but the store-deletion lines did not run on them.
8. strcpy from `static const char[]` at `.rodata+2`: hit at O1/O2/Os, also with frame_dfe disabled (al.c, al2.c).
11. memset inside loops on a partly read buffer (a.c sh, b.c m4): same; shared slots were not looked for in the IR.
Other (1, 5-7, 9, 10, 12): struct copies, memset, memcpy from literals and tables, strcpy BLOCK_COPY shrunk with
   various offsets and sizes, frame-to-frame copies with a moved source (a, b, g, h, j, k, m, s, u, w .c): all same.

**Open.**  Never run by any program: 1172 (store through a TEMP), 1200 (dead BLOCK_COPY deleted), 1229 (clamp), 1236
(unaligned shrink below 64), 1256 (symref move fails). 1241 and 1245-1247 ran only in part of the batches.
Condition 3 is not settled for a STORE or parameter that has a volatile memory operand directly.
dfe_scan, dfe_liveness and dfe_split were not reviewed for correctness.

## `dfe_scan`

- hash: 2d3abdb71d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Records every reference to each frame object as a byte-range access or copy-table entry, and marks escaped
every object that may be reached in a way not followed; always returns 1.

**Needs.**
1. Every operand slot of every live instruction is visited.
2. A frame address, including one-past-end, resolves to the object it was derived from.
3. An address used in any way but those followed (stored, compared, indexed by a variable, non-helper call) escapes its object.
4. A TEMP is followed only if it has one definition, and every read of it is classified.
5. A followed TEMP chain carries the exact offset; a chain not followed escapes the source object.
6. A recorded access covers at least all the bytes the instruction may read.
7. DFE_STORE is given only to a plain non-volatile STORE of known width (it may be deleted).
8. Volatile and llocal accesses are never deleted, moved or shrunk.
9. A helper call is treated as a copy or fill only if it is the library helper, its result is unread and its byte count is a constant value.
10. A struct-result buffer is not read by the callee and has the recorded size.
11. Frame references outside the IR operands (inline asm) escape.
12. Accesses that leave their object escape every object they touch.

**Checked by.**
1. 285 (dfe_nops, with dfe_has_slot3). That no other op has a further slot holding a frame reference: NOTHING.
2. `frame.c: frame_record` guard byte (one-past-end stays in its own record when optimizing); 578.
3. 596, 629, 717, 738, 762.
4. 555, 625-626, 642, 693, 759.
5. 649-672; 762 at the unfollowed definition; 706.
6. 608-610, 721-722, 740-741, 381-385 (helper); dfe_width 251 (complex: to the end).
7. 611, 740 (volatile: 581, 735).
8. 581, 603, 715, 735, 781-786, 411, 419.
9. 366 with ir_opt_helper_table_name, 374-376; 380-381 test that the count is immediate, but not `!nv.is_lval`: NOTHING
   for a count read through a constant address (compare 714, which does test it for an index).
10. 424-426, relying on the front end for sret_calls: NOTHING in this function.
11. 769-771.
12. 201-205, 590-593, 381-384.

**Tried.**  All judged `same` unless said; nothing here broke dfe_scan.
- One-past-end pointers to arrays and structs, read backwards by a callee or memcpy (a, b, h, i, e).
- c.c (`int *e = a + 8; memcpy(out, e - 8, 32)`) is a `hit` at O1/O2/Os, but is `same` with
  TCC_DISABLE_PASS=dead_local_slot: it is the open report dls-vreg-slot-offset-below-seed.md, here with a constant
  delta through a VAR (same line 929-930 read range). Its fix should be checked against out/c.c.
- Constant and variable indexing from derived pointers, ternary of two arrays, long pointer chains (j, n).
- Struct result, by-value argument, memcpy result used, memmove overlap, long long read as int/char (k).
- _Complex elements, volatile array with a memcpy, address TEMP in a loop, asm "m" operand (l).
- String and array initializers with copies from the middle (m); pointer arguments with negative offsets (n).
- Volatile pointer into an array, non-constant memcpy count, chained struct copies (o).

**Open.**
- Need 9: not run. No host-comparable program was found for a count loaded from a fixed address, and the IR spelling of
  that operand was not inspected.
- Need 1: only the ops dfe_has_slot3 names were taken on trust.
- Never ran in any program: the rejections of a non-immediate or too large delta (661, 664, 667-668), a constant
  index through a TEMP (720-729), the inline-asm escape (770-771).
- LEA with an lvalue source would be recorded as a read (606) and not escaped (705 skips lvalues); whether any pass
  emits one was not checked.

## `dfe_undef_loads`

- hash: 83afc5ca36
- status: draft
- report: undef-narrow-load-widened-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  It NOPs each direct frame LOAD of bytes that no recorded access may write, when the loaded TEMP only
feeds plain STOREs, and returns the count so that `dfe_undef_stores` drops those STOREs.

**Needs.**
1. Every write the IR makes to a candidate object's bytes is recorded as an access that marks `wr`.
2. Writes the IR does not show (inline asm, setjmp, VLA, nested functions, prologue) cannot reach a candidate.
3. A write through an address that leaves the object, or an address that names a neighbour, does not hide a write.
4. Objects that share bytes are not judged separately.
5. The loaded TEMP has one definition, this LOAD.
6. Every other reference to the TEMP is the value of a STORE that may be dropped.
7. The LOAD is not volatile, and all the bytes it reads are unwritten.
8. Dropping the STORE leaves a destination value the program is allowed to see.

**Checked by.**
1. frame_dfe.c:606-620 (direct), 728 and 731-743 (through a TEMP), 788 (copy, fill, image), 424-427 (struct result),
   629 and 762 (anything else escapes); marked at 1722-1742.
2. frame_dfe.c:1715 and 769-771 (asm), `dfe_eligible` 328-346. Prologue writes: no line here; `dfe_frame_off`
   (223) skips parameter operands.
3. frame_dfe.c:204 for accesses through TEMPs. A direct frame operand folded to one past the object: not in this
   file; the dumps showed 4 spare bytes in each array's record, so `a+N` stayed in its own object.
4. frame_dfe.c:1828-1834.
5. frame_dfe.c:1775.
6. frame_dfe.c:1757-1765 and 1775-1776.
7. frame_dfe.c:581, 1776, 1778-1786.
8. NOTHING for a destination wider than the loaded value (report). Equal width: an unspecified value either way.

**Tried.**
- 2, prologue: struct, over-aligned, HFA-like and K&R parameters (`out/param.c`, `out/param2.c`): same or missed.
- 3: one-past pointers to arrays and structs (`out/past.c`, `out/past2.c`): objects escaped, deletion not reached.
  Biased indices `a[i-100]` (`out/bias.c`): escaped.
- 1: complex and union part reads, struct results, indirect struct results, byte, short and unaligned writes
  (`out/cplx.c`, `out/ret.c`, `out/del2.c`, `out/del3.c`): same, with the deletion lines run in del2 and del3.
- 8: `out/wide.c`, `out/wide2.c`: hit.

**Open.**
- Condition 1 is attacked, not proven: only a few forms reached the deletion itself.
- Condition 3 depends on the front end's padding, which was seen only in dumps of 16-byte and 32-byte objects.
- `dfe_scan` was read only for how it records accesses.
- `dfe_undef_stores` on narrow TEMPs that no pass defines was not run against condition 8.

## `dfe_undef_stores`

- hash: 1a9f3b361d
- status: draft
- report: ub-elide-store-indexed-base-as-def.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Turns into NOP every non-volatile plain STORE whose value is a TEMP that is referenced only as the value of such stores.

**Needs.**
1. No instruction defines the deleted value's TEMP.
2. Every operand slot of every instruction is scanned, including the fourth one.
3. Nothing defines a TEMP outside the operand pool (asm outputs, phis).
4. No other use reads the TEMP (address, deref, struct value).
5. A volatile destination keeps its store.
6. The destination keeping its old bytes is indistinguishable: the TEMP is undefined because the program never wrote it, not because an earlier pass lost its definition.
7. TEMP numbers outside the arrays are never deleted.
8. The caller's access records do not keep the deleted stores after the second call (line 1928).

**Checked by.**
1. 1668-1672: any reference other than a store value, a dest included, sets `other`; 1687.
2. 1658-1661, `dfe_nops`; `ir/gen/config.c` lists every opcode of the enum (compared).
3. 1645 for asm; phis: `regalloc_entry.c` runs `ra_resolve_phis` (3217) before `tcc_ir_frame_dead_bytes` (3504).
4. 1668-1672, and 1683-1684 repeats the same operand test.
5. 1687 (`tcc_ir_access_is_volatile`; depends on the operand carrying the mark).
6. NOTHING
7. 1666, 1687.
8. `tcc_ir_frame_dead_bytes`: `round--; continue` rescans the IR.

**Tried.**
6. Tagged unions and partial structs by value, switch and loop-carried partial writes, setjmp, varargs, memcpy and escaped copies: no difference attributable to this function.

**Open.**  The programs do not isolate which deletions happened in each case; a "same" only shows lines 1689-1690 ran in some. Phi resolution omitting a copy it owes was not examined. `dfe_undef_loads` was not reviewed. The hits found here (`out/g.c`, `out/r/h2.c`, `out/ub_elide_base.c`) are in `tcc_ir_opt_ub_only_body_elide`, not this function: see `ub-elide-store-indexed-base-as-def.md`.

## `dfe_indexed_base_slot`

- hash: 8577ad6f13
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the operand slot holding the base of an indexed access: 0 for STORE_INDEXED, has_dest (1) for LOAD_INDEXED, -1 otherwise.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Verification (opus): out/d1-d4 reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_set_live`

- hash: ba2ba9edf5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks bytes [lo,hi) of object o live, clipped to the object's span; ignores o<0.

**Needs.**  1. lo>=0 (negative lo would index before the array)
2. o is a valid object index or <0

**Checked by.**  1. dfe_add (frame_dfe.c:201) turns lo<0 into an escape and returns the sink, so no stored acc has lo<0; dfe_liveness passes only stored accs.
2. line 799 for o<0; accs hold valid o.

**Tried.**  Verification (opus): out/d1-d4 reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_liveness`

- hash: 56381e43d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes per-byte liveness: escaped objects fully live, read accesses live, and fixpoint propagation of liveness from a copy's destination bytes to its source bytes (all of it for copies into untracked memory).

**Needs.**  1. every read of a tracked byte is recorded as a DFE_READ acc (or object escaped)
2. cp->soff+b and cp->doff+b stay inside the objects' live arrays
3. only DFE_COPY propagates; BC/SET/other kinds have no source bytes
4. the loop terminates (monotone 0->1)

**Checked by.**  1. dfe_scan/dfe_add (callers outside the group)
2. NOTHING in this function; dfe_add range-checks acc ranges, copy ranges are checked where DfeCopy is built (not read)
3. line 821
4. only 0->1 writes, line 829/835

**Tried.**  Read the copy construction only through callers listing; no program. Verification (opus): out/d1-d4 reached it (judge line counts), judged `same`.

**Open.**  Whether every DfeCopy's soff+n<=span and doff+n<=span is ensured at construction (dfe_scan, not in group).

## `dfe_nop_call`

- hash: 8ce8d6cc40
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Removes a library call: its FUNCPARAM instructions are nopped by ir_opt_nop_call_params and the call becomes NOP.

**Needs.**  1. call indexes a FUNCCALL whose params belong to it
2. the call's result is unused (or void)
3. the call has no other side effect (pure helper memcpy/memset)

**Checked by.**  1. callers 1202/1243/dfe_forward_images take cp->call recorded by the scan
2. NOTHING here; helpers return dest unused or the caller replaced it (memcpy result)
3. callers only create copies for named helper-table callees (dfe_callee)

**Tried.**  Not run; the callers' selection was read. Verification (opus): out/d1-d3 reached it (judge line counts), judged `same`.

**Open.**  Whether a memcpy whose return value is read can reach a DFE_COPY.

## `dfe_temp_movable`

- hash: 243a24ba06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when t<0 (no TEMP carries the address) or the TEMP has exactly one definition and exactly one reader.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Verification (opus): out/d1, d2, d4 reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_shift_symref`

- hash: cc7ca36705
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds `by` to the addend of the SYMREF operand at pool slot `pool` by appending a new symref entry and repointing the operand; returns 0 when it cannot.

**Needs.**  1. the operand is a SYMREF (checked)
2. idx fits the field (16 bit for STRUCT; checked)
3. the new addend does not overflow int32
4. pool entry is not shared with another instruction's operand (the operand slot is rewritten in place)

**Checked by.**  1. line 860
2. line 866
3. NOTHING (by is bounded by the copy size)
4. caller uses cp->spool of the copy's own call param, a per-instruction slot

**Tried.**  Read tcc_ir_pool_add_symref: the pointer `sr` is read before the add and not used after (op is re-fetched after the realloc, line 863) -- correct. Verification (opus): out/d4 (an image copy shrunk to a by-value member argument) reached it (judge line counts), judged `same`.

**Open.**  Whether cp->spool could be shared by two operands via pool dedup.

## `dfe_image_bytes`

- hash: dd82c73e31
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fetches `len` bytes at addend+extra from the read-only, defined, non-weak .rodata symbol that a SYMREF names, when no relocation overlaps; used to fold image copies into constant words.

**Needs.**  1. operand is a pure address (not an lval)
2. symbol is not weak/tentative/dllimport and is defined in a non-writable, non-NOBITS section
3. the range lies inside the symbol's size and the section data
4. no relocation overlaps
5. the symbol is not an alias of a writable object / the bytes are final at this point of compilation

**Checked by.**  1. line 972
2. 975-982
3. 984-988
4. 989-997 (4-byte reloc width)
5. NOTHING (alias of const object points at same bytes; a tentative/extern const defined later is excluded by esym st_shndx)

**Tried.**  Read; alias guard line 986 uses st_value of the symbol the operand names, so alias symbols resolve to the same bytes. The unaligned-symbol issue is the known open report. Verification (opus): out/d1, d4 reached it (judge line counts), judged `same`.

**Open.**  Section data still being appended (a const defined after this function) -- off+len check against data_offset only.

## `dfe_plan_const`

- hash: 97e302d394
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Plans constant word stores replacing a fill or .rodata image write whose live bytes sit in few words; returns 1 and records a DfeLower, else 0.

**Needs.**  1. call is not a jump target
2. an image copy has a symbol source
3. destination start is 4-aligned and live words lie fully inside [0,n)
4. fill value is a constant immediate
5. image bytes are known (dfe_image_bytes)
6. plan saves at least 16 bytes
7. every dead byte may be dropped (liveness)

**Checked by.**  1. line 1008
2. 1010
3. 1013, 1043 (a<0 or a+4>n rejects partial live words)
4. 1025
5. 1046
6. 1052
7. dfe_liveness result l[]; bytes outside planned words are dead by construction

**Tried.**  Read only; image bytes are copied at plan time, equal to what the BC/memcpy would copy. Verification (opus): out/d1, d2, d4 reached it (judge line counts), judged `same`.

**Open.**  Image alignment of the source symbol is the known open report (affects the non-lowered path); `nm` NULL with strstr guarded.

## `dfe_lower_cmp`

- hash: b9ccbb202b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator ordering DfeLower by descending `at` (last call first).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Verification (opus): out/d3 (two copies lowered to word moves in one function) reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_frame_word`

- hash: f035d9eba3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a non-volatile int32 frame operand (lval STACKOFF, no vreg) at the given frame offset.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Verification (opus): out/d1-d3 reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_new_quad`

- hash: d8d9177953
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a zeroed instruction of the given op and line with a fresh orig_index.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Verification (opus): out/d1-d3 reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_block_end`

- hash: d94239135b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for ops that leave straight-line flow (jumps, returns, switch, longjmp, builtin apply/return, inline asm).

**Needs.**  1. every op that transfers control or can transfer it is listed
2. entries into the run are caught by the caller (is_jump_target), not here

**Checked by.**  1. the list; FUNCCALL is not listed (returns, calls cannot reach a non-escaped D)
2. dfe_forward_images:1434 `j>first && is_jump_target`

**Tried.**  Read the caller scan; hidden entry via computed-goto label is a jump target; no program. Verification (opus): out/d1 reached it (judge line counts), judged `same`.

**Open.**  Calls that may longjmp/setjmp (setjmp re-entry to a non-escaped D) not examined.

## `dfe_names`

- hash: 9808a61b35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when instruction j has an operand that is a frame operand inside object o or a TEMP whose followed object is o.

**Needs.**  1. every operand slot is looked at (dfe_nops includes slot 3)
2. tobj covers every TEMP carrying an address into o, including TEMPs derived by ADD
3. a FUNCPARAMVAL/inline asm that names o is seen

**Checked by.**  1. line 1318/1319 with dfe_has_slot3
2. NOTHING here: tobj is filled by dfe_scan; a derived TEMP not followed would not be seen -- but dfe_scan escapes objects whose address flows elsewhere (not re-read)
3. operand loop covers FUNCPARAMVAL

**Tried.**  Read only. Verification (opus): out/d1 reached it (judge line counts), judged `same`.

**Open.**  tobj propagation through arithmetic on a TEMP in dfe_scan not reviewed.

## `dfe_write_pool`

- hash: 84dd6bd5df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the pool index of the operand naming the write's destination (and its alignment unit 4 or 8), or -1 when the write cannot be moved.

**Needs.**  1. a STORE's operand is the frame operand itself
2. FIXED/copy destination TEMP has no other reader
3. kept copies are not moved
4. unit 8 only for __aeabi_*8 helpers whose destination was 8-aligned

**Checked by.**  1. line 1338 (a->pool set by the scan)
2. dfe_temp_movable 1340/1342
3. line 1342
4. line 1348 name suffix; caller checks delta % unit (1418)

**Tried.**  Read only; suffix '8' test also matches names like memcpy8 only through the helper table, so user functions are excluded by dfe_callee. Verification (opus): out/d1 reached it (judge line counts), judged `same`.

**Open.**  Whether a DFE_SET write with unit 4 helper (memset4) after memset8 name logic is right for 8-byte alignment.

## `dfe_range_cmp`

- hash: c8efac3794
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator ordering [lo,hi) int pairs by lo, then hi.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Verification (opus): out/d1-d4 reached it (judge line counts), judged `same`.

**Open.**  nothing

## `dfe_obj_cmp`

- hash: c75da95323
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Orders DfeObj by start offset for qsort.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_find`

- hash: ee7b119e84
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary-searches the sorted objects for the one containing frame offset off, or -1.

**Needs.**
1. objects are sorted by start (dfe_obj_cmp qsort, frame_dfe.c:1821)
2. objects do not overlap, else binary search can miss a containing one
3. span>0 for all objects, else mid arithmetic misreads (zero/negative-span objects are only flagged escaped, still in the array)

**Checked by.**
1. frame_dfe.c: dfe_obj_cmp qsort at 1821
2. NOTHING (frame_objs are assumed disjoint; not enforced here)
3. NOTHING (1825 escapes bad spans but keeps them in the searched array)

**Tried.**  a1.c (adjacent struct/array/union locals with memcpy/memset) and a2.c (complex, short, char, long long locals): same. No overlapping-object program was built.

**Open.**  Whether the front end can emit overlapping frame_objs (unions, nested scopes sharing slots) is unchecked.

## `dfe_escape_at`

- hash: 8d046191c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks object o escaped (once), recording line and instruction; no-op for o<0.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_escape_range`

- hash: a5b92f1ab9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Escapes every object overlapping frame bytes [lo,hi).

**Needs.**
1. the range is non-empty (hi>lo) or the caller escapes the object itself
2. lo/hi are absolute frame offsets

**Checked by.**
1. NOTHING for empty range: dfe_add:204 with hi<lo escapes nothing, but callers pass rel>=0 and rel+w>lo so unreachable
2. dfe_add:204 adds start; frame_dfe.c:383 passes off

**Tried.**  a1.c ran it; no failing program.

**Open.**  frame_dfe.c:383 passes hi=0 for an unknown count, which escapes objects from off up to frame offset 0; not tried.

## `dfe_add`

- hash: 50d50e5bf3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records an access (kind, object, byte range) or returns a sink if it escapes or is out of the object.

**Needs.**
1. lo>=0 and hi<=span else neighbours escape (204)
2. an escaped object records nothing (207)
3. hi<=lo means whole object (209-210)
4. if o is out of range but range empty, o itself is not escaped

**Checked by.**
1. frame_dfe.c: dfe_add:201-205
2. frame_dfe.c: dfe_add:207
3. frame_dfe.c: dfe_add:209
4. NOTHING: a hi<lo call would escape nothing; callers (426: rel+sret size, 611: rel+w with w>0) never give that

**Tried.**  a1.c, a2.c: same (204-205 were not reached by either).

**Open.**  Over-reach path 204-205 (access past object end into a neighbour) never exercised; sret size 0 with cid valid is excluded by the check at 424.

## `dfe_frame_off`

- hash: 4f1af92ed5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the negative frame offset when op is a non-vreg, non-param local/stackoff operand.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_set_off`

- hash: 0ed19e49f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes a frame offset back into a STRUCT operand's int16 aux_data or into imm32.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  a1.c/a2.c did not run it. v1.c (verifier: a 400-byte memcpy into a local of which only a[50..89] is copied out, a struct copy of which only the tail is read, a byte buffer through a pointer read at 40/44/60/90): same, 4 of 5 lines ran (the imm32 branch; 242, the STRUCT aux_data branch, not reached).

**Open.**  Truncation to int16 is guarded by dfe_off_fits at the rebase call (516); the line 1260/1264 shifts were not checked here.

## `dfe_width`

- hash: e81b36d94f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of a scalar access; 0 (unknown, to the object end) for complex and everything else.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  Narrow loads of bool/enum btypes not examined.

## `dfe_temp_index`

- hash: cd5e235b94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Temp vreg position if below ntemp, else -1.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_has_slot3`

- hash: c8c0123919
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops with a fourth operand slot (MAC, indexed load/store, SELECT).

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_nops`

- hash: 37f281c6c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand count of an op from irop_config plus the slot-3 flag.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  Other ops with a fourth operand slot (not in dfe_has_slot3) would be undercounted; not tried.

## `dfe_callee`

- hash: 4cd078411c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Library-helper name of a call's SYMREF callee, or NULL.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_helper`

- hash: 0b1f02898c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a helper name as copy/set and gives the count parameter index, -1 otherwise.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  trivial; ran in a1.c/a2.c without difference.

**Open.**  nothing

## `dfe_eligible`

- hash: afd90ea45e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether the pass may run on this function.

**Needs.**
1. optimizing, no debug/bounds-check
2. no frame relayout, objects exist, not variadic, no static chain/captures/nested functions
3. no computed goto or returns-twice call
4. no VLA/setjmp ops
5. asm goto and other hidden entries are not an issue

**Checked by.**
1. frame_dfe.c: dfe_eligible:323
2. 325-327
3. 332
4. 334-345
5. NOTHING for asm goto (hidden-entry class; whether it is in is_jump_target was not checked)

**Tried.**  a1.c, a2.c: same (eligible true).

**Open.**  asm goto entries and other hidden-entry paths unexamined; no program run.

## `dfe_note_other_side`

- hash: 8bd0e00d18
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For each copy of a call without a frame source, records a SYMREF non-lval source as movable (spool, ssym).

**Needs.**
1. the source param operand is a SYMREF without lval (a plain address) not a deref'd value
2. the source symbol's offset addend is not changed by a later move
3. call_param index 1 is the source for memcpy-like calls

**Checked by.**
1. frame_dfe.c: dfe_note_other_side:448
2. NOTHING (addend/alignment of the symbol is not checked here; see strcpy-block-copy-unaligned-source-symbol.md for the related alignment)
3. frame_dfe.c: dfe_helper nidx; the copy kind is DFE_COPY only

**Tried.**  a1.c ran the function (lines 445, 449 not reached): same.

**Open.**  A SYMREF source with is_lval=0 and nonzero addend is not tried; alignment of the symbol is the open report's subject.

## `dfe_add_rec`

- hash: 0d9cb0149f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Appends one 5-word frame-object record (start, size, size, flags, scope_start) to ir->frame_objs, growing the array by doubling.

**Needs.**
1. The array has room for one more record before the write (count < cap after growth).
2. The realloc'd pointer is used afterwards; no pointer into the old array is used after the call.
3. Record layout matches frame.c (o[0]=start, o[1]=span, o[2]=size >= 1, o[3]=flags, o[4]=scope_start).
4. The new piece lies inside the object it was split from and is not zero-length (size >= 1).
5. The byte size of the realloc does not overflow.

**Checked by.**
1. frame_dfe.c:1483-1487 (grow when count == cap; the first growth gives 32).
2. frame_dfe.c:1488 reads ir->frame_objs after the realloc. Caller: the first piece reuses the original record, re-derived at frame_dfe.c:1592/1603 before any add. `rec` is not touched after an add. The DfeObj array is a separate copy (frame_dfe.c:1818).
3. frame_dfe.c:1489-1493, same order as frame.c:85-89. o[2] = size here, but frame.c uses size > 0 ? size : 1; see 4.
4. Callers: frame_dfe.c:1597 (lo > at) and 1608 (hi > lo), both guard size > 0.
5. NOTHING (cap is int, 20 bytes per record; it would need about 100M records, so unreachable in practice).

**Tried.**
5. Nothing run. The function is 14 lines of array growth; the overflow needs about 10^8 frame objects.
- v1.c (added by the verifier): `struct S a = mk(x); b = a; c = b; sum(c)`, frame_dfe splits a partly used object: same, 9 of 11 lines ran (not 1485-1486: the array already had room).

**Open.**  Only v1.c (verifier) ran it; the growth branch (1485-1486) never ran. Sonnet judged no programs, because the only way to reach this function is the DFE splitting of a partly-used frame object, and that logic is in the caller (frame_dfe.c:1530-1613), which I did not review beyond the part shown. The caller's ranges are clipped to ob->span at 1542, and lo < hi is kept by the sort and merge. I did not check the non-merged case where lo > hi.

## `dfe_addr_param`

- hash: 31025f2764
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Records an object's address passed as a call parameter: a memcpy/memmove/memset-family helper with a constant in-range count and an unused result becomes a tracked copy/set entry; an sret destination becomes a fixed access; anything else escapes the object.

**Needs.**
1. The parameter has a call (call >= 0), else the object escapes.
2. The callee is a library helper of this name, not a user function with the same name (dfe_callee).
3. Only the destination (idx 0) and, for copies, the source (idx 1) are the object's address; the count index matches the helper's signature.
4. The result of memcpy/memmove/memset is not read.
5. The count is a constant, positive, bounded, and [rel, rel+n) lies inside the object; otherwise every object the range touches escapes.
6. Both sides of one call share one table entry.
7. In a body with volatile accesses, a helper's access not proven non-volatile keeps the call.
8. An sret destination reaches past the end of the object into escape, so it is never treated as a full overwrite of a smaller object.
9. Overlap in memmove or same-object copy is not assumed disjoint.

**Checked by.**
1. frame_dfe.c:358
2. frame_dfe.c:366 (dfe_callee, ir_opt_helper_table_name)
3. frame_dfe.c:376 (idx test; nidx from dfe_helper)
4. frame_dfe.c:369-376
5. frame_dfe.c:381-386
6. frame_dfe.c:388-402
7. frame_dfe.c:411, 419
8. frame_dfe.c:426 (dfe_add escapes past the end)
9. NOTHING in this function (the copy's consumer decides; not reviewed)

**Tried.**
9. a1.c (memmove overlapping in one array, copy back then modify source), a4.c f (memcpy within same array, adjacent ranges): same.
Also a1-a4: struct copies, sret calls, volatile body, pointer-offset addresses, result-used memcpy, 600-byte copies: same.

**Open.**  Weak: line 360 (call < 0) never ran. (Corrected 12-11 from the verdicts: 383-385, the escape of a count that is not a constant in range, ran in a2.c; 424-430, the sret path, ran in full in a3.c.) The consumers of DfeCopy (overlap, order of the two sides, keep) are outside this function and were not read. Only 4 programs.

## `dfe_forward_images`

- hash: f6d8ce1e3a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a copy `memmove(&D+dk, &S+sk, n)` whose source object S is written once-over and read only by that copy, it retargets S's writes (stores, block copies, fills, a callee's struct result) onto D at the same relative offset and deletes the copy; returns the number of copies removed.

**Needs.**
1. S and D are distinct, non-escaped objects, D 4-aligned; no other copy has used either in this round.
2. Every access to S is a write (STORE/BC/SET/COPY/FIXED) before the copy, inside the copied range, or the copy's own CSRC; there is at least one.
3. The writes cover every byte of the copied range, so no old D byte survives that the copy would have replaced.
4. delta = D place - S place is a multiple of 4 (of 8 for an 8-aligned helper) so each write's alignment promise holds.
5. A moved operand can still encode the new offset (STRUCT operands: 16 bits).
6. Each moved write's address TEMP has no other reader (it is moved with the write).
7. From the first write to the copy there is one straight run: no jump target (hidden entries too) after the first instruction, no block end.
8. Nothing in that run names D (directly or through a TEMP), except the copy's own arguments and the TEMP carrying D's address, so D's old bytes cannot be observed in the gap.
9. No write is after the copy.
10. The pool operands moved are the ones that name the destination (not a source or size operand).

**Checked by.**
1. 1371 (kind, S==D, keep, escaped, used[], start&3); used[] set 1464
2. 1380-1400 (kind filter 1382, a->i >= call and lo/hi range 1391, nw 1401)
3. 1407-1427 (cov array)
4. 1403-1404 (delta&3), 1417 (delta % unit)
5. 1419
6. 1393-1395 via dfe_write_pool/dfe_temp_movable (tuses==1)
7. 1434 (is_jump_target), 1438 (dfe_block_end). That is_jump_target is set for an address-taken label (&&l) is NOTHING seen here: e1.c r1 never reached the run check (blocked earlier), so it is attacked, not guarded.
8. 1443 (dfe_names), 1440-1441 exceptions. Whether tobj follows a derived TEMP (p = &D+k computed before the run, used in it) is guarded only if tobj covers ADD chains: d1.c p1/p4 were refused before the rewrite (1392/1395 and 1405 not run), so unproven.
9. 1391 (a->i >= call)
10. dfe_write_pool returns a->pool / cp->dpool, recorded by the scan (frame_dfe.c scan, not reviewed here): NOTHING in this function.

**Tried.**
- b1.c f1-f4, b3.c g2-g4: block-copy / mk() struct-result forwarding into the first member of a wrapper struct: same, rewrite 1449-1465 ran in b1/b3.
- d2.c q1-q4 (conditional store to D, double copy into one D, copy of a copy, write to D after copy): same, rewrite ran.
- d1.c p1-p4 (store to D through a pointer/index/pointer-to-struct inside the run): same, but refused before the run check, so they do not test 8.
- e1.c r1-r3 (computed goto / goto into the run, loop re-entry): same, refused earlier.
- c1/c2/b2/b4 (S = memset + stores, 40000/70000-byte frames for the 16-bit STRUCT offset): same, but missed lines 1403-1465: S built by memset+stores fails dfe_temp_movable (1395), so 1419-1420 (offset width) never ran.
- a1-a4: a1/a2 reach the candidate checks (67-69 of 97 lines) but are refused before the rewrite (1449-1465 not run); a3/a4 (struct of 8 ints expanded to stores before this pass) reach no candidate (missed).

**Open.**  Weak: the rewrite ran only for forwarding a callee's struct result and a few copies; 1418-1420 (alignment unit, offset width), 1428, 1435 (jump target in run), 1439, 1442 never ran. Not shown to run: S with memset+stores, 8-aligned helpers (unit 8), STRUCT offset overflow, hidden entries inside the run, derived address TEMPs in the run. dfe_names' coverage of derived TEMPs is the likeliest weak point. Nothing in the 97 lines left unreviewed, but the scan that fills cp/acc (dpool, first_param, tobj) was not.

## `dfe_plan_words`

- hash: c849e00aa2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Decides whether a mostly-dead struct copy (memcpy/memmove helper CALL or BLOCK_COPY into a frame object) can become up to 4 load/store word moves of its live words, and records the plan (and READ references) for dfe_insert_words.

**Needs.**
1. The copy is a plain DFE_COPY, a whole number of words, and its CALL is not a jump target (the moves go where the call was).
2. Destination words are 4-aligned in the frame (object start and offset).
3. Source is either a frame object with 4-aligned words, or a pointer the helper name promises 4-aligned.
4. Source and destination do not overlap (word order would change a memmove).
5. A source that may be volatile is read exactly as the copy read it.
6. A source pointer vreg still holds the same value at the call, and memory it points to is not changed between the param and the call.
7. Every word with a live byte is moved, and no more than DFE_LOWER_WORDS fit.
8. Source offsets for the pointer case are relative to the pointer (soff 0 for it).
9. New references keep the moved dst/src words in their frame pieces.

**Checked by.**
1. frame_dfe.c:885 (kind, ssym, n&3, is_jump_target of the call).
2. frame_dfe.c:888.
3. frame_dfe.c:904 (object case); 913 helper4 by name suffix '4'/'8' (pointer case) -- name only, see Open.
4. frame_dfe.c:908 (same-object case only; a pointer source cannot alias a non-escaped destination, by dfe_add/escape in the caller, not checked here).
5. frame_dfe.c:898 (a volatile destination makes its object escape, elsewhere).
6. frame_dfe.c:917-927 (redefinition of the vreg, or any op but ASSIGN/LEA/ADD/LOAD between).
7. frame_dfe.c:932-944 (any live byte in the word; 939 gives up past 4 words).
8. NOTHING (no line states it; it holds if DfeCopy for a non-frame source has soff 0, not read in this function).
9. frame_dfe.c:955-962.

**Tried.**
8. c1.c, c2.c, b1.c, b2.c, e1.c: copies from pointers, from p+k, from array elements, into a field of a wrapper object, into a loop-carried struct: all "same" (outputs agree). The pointer path (has_sptr, 913-928) ran in c1.c, c2.c, b2.c, e1.c (and a4.c); b1.c took the frame-object path only (917-928 not run; verifier re-judge).
Overlapping memmove inside one array (e1.c m1/m2) and objects at partial offsets (c2.c d1/d2/d5) also "same"; e1.c never reached the overlap check at 908 (903-909 not run), so condition 4 for one object was run only on its non-overlapping side by a4.c, b1.c, c1.c, c2.c. b3.c is unclean (signed overflow in the program).

**Open.**
- Lines 922-926 (an op between the source param and the call) never ran: the params are consecutive PARAM0..2 then CALL in every program, so the guard loop is vacuous in what I could write; its correctness is unchecked.
- helper4 is judged from the callee name only; a user function named like a helper is excluded by ir_opt_helper_table_name, not re-tested.
- The volatile case (899) never ran (func_has_volatile_access with a volatile source): no host can observe skipped volatile word reads, so untested.
- Condition 4 for a pointer source relies on escape analysis in other functions.
- 947 (hull too small) and 889/895 not reached.
- Weak: no bug found; programs mostly agree at all levels and only the common path ran.

## `dfe_rebase_indexed`

- hash: c377cc866c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a TEMP that holds `&frame_object + off` (defined once by ASSIGN/LEA) and is read only as the base of constant-index LOAD_INDEXED/STORE_INDEXED, it moves the address up by the lowest index and lowers every index by the same amount, so the same bytes are named from where they are.

**Needs.**
1. Every read of T is as the base of an indexed op (count[t] == tuses[t]), so no other reader sees the moved address.
2. Every index is a non-negative IMM32 below DFE_MAX_SPAN, not an lval, and the scale is none or immediate 0 (the index is in bytes).
3. T has exactly one definition, an ASSIGN/LEA of a non-lval frame address with no src2, naming a negative offset (a front-end object, not a param or VAR home).
4. The object of T is known (tobj) and not escaped (no inline asm, no volatile or llocal access, no unknown reader).
5. The new offset stays below 0 and fits the operand (16 bits for a STRUCT btype).
6. The decision for T is made for all of its accesses before any index is rewritten (poisoned T stays untouched).
7. The index operand and the base slot are found by the same layout for LOAD and STORE (has_dest + 1 is the index).
8. The new base still lies inside the same object, so later object lookup (dfe_find) and piece analysis see the same bytes.

**Checked by.**
1. frame_dfe.c:499 (count[t] != tuses[t]); tuses counted in dfe_scan 548-558.
2. frame_dfe.c:484-488 (tag IMM32, !is_lval, scale 0, range); non-constant poisons with lowest=-1 (488), 499 resets to 0.
3. frame_dfe.c:499 (tdef < 0), 506-511 (op, has_src2, not lval, dfe_frame_off).
4. frame_dfe.c:499-500 (tobj, escaped) and 916 (inline_asm_count); volatile/llocal escape in dfe_scan 581-584, 714-718.
5. frame_dfe.c:510-511.
6. frame_dfe.c:473-492 (whole loop) before 493-518 and 519-530.
7. NOTHING beyond reading the operand layout: base slot 0 / has_dest, index has_dest+1 match tcc_ir_op_get_src2 (tccir.h 1770) by arithmetic, not by a check.
8. NOTHING: it holds only if the access is in bounds in the source; for a valid program an out-of-object index is undefined, so no line ensures it. dfe_scan's own check (722, `at` bound only by DFE_MAX_SPAN, not the object span) does not either.

**Tried.**
- 7: stores and loads at constant indexes into int/short/char/long long/double/struct-element arrays (c1-c3, d1-d3, e1-e3, h1) at -O0..-O2: same; the rewrite (505-530) ran in c1, c2, d1, e1 and h1 (also f3, g1), not in c3, d2, e2, e3 (25 lines each: the index loop 479-491 found no indexed access to rebase).
- 8: the same shapes with the whole object copied out afterwards (struct assign, return by value, memcpy), 2D arrays, unions, huge (36 KB) objects (d1, e2, e3, g1): same.
- 5/6: constant mixed with variable index on one object (f1), address escaped through a call or a second pointer (f2, g2), conditional pointer choice: same; the poison and escape paths ran.

**Open.**  Weak: only about 10 of the 56 lines of failure paths ran (513-514 off-fit reject and 527 never ran, 482 only partly). The shape that reaches it is narrow: a big struct initialised from a const image, then constant-index stores through a TEMP. The STRUCT-btype 16-bit offset path was not reached. A pass that later makes the index non-immediate (e.g. after a pointer-in-frame spill) was not tried. 18 programs; a1/b1 reached it (32 lines) but were refused before the rewrite.

## `dfe_split`

- hash: d5d555f538
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For each non-escaped frame object of span >= 16, merges the 8-byte-rounded ranges of its live accesses and splits its frame record into one record per referenced range plus unreferenced gap records (relayout later drops or packs them); returns the piece count.

**Needs.**
1. Every live access (not dead, not a gone copy) contributes a range that contains all bytes it can touch, including the copy range for DFE_COPY/CSRC.
2. A pointer-derived access also keeps its root offset (base) in the same piece as the bytes it reaches.
3. Overlapping ranges are merged, so no access straddles two pieces; touching ranges may stay separate, which is only safe if nothing straddles the boundary.
4. Ranges lie inside [0, span): lo >= 0, lo <= hi <= span, so `covered` and the gap sizes are not negative.
5. Pieces and gaps tile [0, span) exactly: no byte lost, none twice, flags and scope_start kept.
6. The first piece reuses the original record, re-fetched after dfe_add_rec reallocates frame_objs.
7. A piece keeps the alignment its contents need (8-byte lo/hi, but base may be only 4- or 1-aligned; flags copied unchanged).
8. Objects that are escaped, or have no live access, are left alone (the latter for relayout to drop); frame_index_objs is invalidated when any split happens.
9. rng, head and next are sized for nobj, nacc and the range count, and are freed.

**Checked by.**
1. 1520 (dead), 1526 (gone), 1527-1531 (copy range); how the accesses are built is in another function, not looked at.
2. 1534-1537.
3. 1554-1567 (sort, then `<` against the running end).
4. NOTHING (hi is clamped to span at 1540; lo is not clamped, and the lo >= 0 and lo <= span bounds rest on dfe_add and the callers).
5. 1584-1612 (`at` advances to hi; gaps at 1587; the last pass at r == m emits the tail up to span).
6. 1592, 1603 (rec re-read), 1582 (flags read before).
7. NOTHING (flags copied at 1593/1604/1597/1608; lo/hi are rounded to 8 relative to ob->start).
8. 1513 (escaped, no head, span < 16), 1552 (nr == 0), 1618.
9. 1502-1509, 1542-1546, 1614-1616.

**Tried.**
- 4: c1.c, a1.c: the split did not run in them (missed); nothing negative reached in the others (a2-a4, b1-b3, c2, c3, d2, d3 all same).
- 7: c2.c: char buffer, two 8-byte memcpy at 16 and 56 with a 1-byte neighbour: same. Over-alignment of a piece (inherited flags with 16-aligned content split at 8) is unobservable without taking the address, which escapes.
- Split shapes: structs with int, double, long long members and gaps (a2, a3, a4, b2, b3, c3), memset/memcpy partial ranges (b2, c3, d3): all same, 68-78 of 89 lines ran.

**Open.**  Line 1537 (base above hi) never ran; 1535-1536 (base below lo: a pointer-derived access whose root lies below its bytes) ran in a4.c, b2.c, d3.c, 1541 (clamp to span) in b2.c, 1561 (partial overlap extend) in a4.c, b2.c, c3.c, d3.c, 1521 (dead access) in b2.c, all `same` (verifier's correction 2026-12-11: the draft said these never ran). Lines 1553 (no live access) and 1575-1578 (debug print) never ran. a1.c, c1.c, d1.c were missed; b4.c and d4.c unclean (hosts disagree). Accesses whose range lies past span (not valid C) were not tried. The code that builds acc ranges (dfe_add, the TEMP follower at 640-760) and relayout were not reviewed.
