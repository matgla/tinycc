# source/opt/ssa/memory/copy_fwd.c

## `cfw_clobbers`

- hash: d776ae1a4e
- status: draft
- report: copy-fwd-ignores-call-result-in-slot.md
- by: Claude Haiku 5.5 (claude-haiku-5-5), 2026-12-03
- kind: fact

**Says.**  It returns 0 only when instruction `j` provably cannot write the destination bytes `[dlo, dhi)` or the source S (a frame object, a read-only or writable symbol, or a pointer) that the copy reads.

**Needs.**

1. Every memory write the instruction makes is seen: a destination's width (8 for 64-bit, 4 when the width is unknown) and the ranges of BLOCK_COPY, STORE_INDEXED and calls.
2. A write through a pointer reaches a frame S only after its object has escaped by `j` (`esc[j]`); a read-only symbol S is written by nothing.
3. Besides its result (8), a call writes only what it names: its arguments, its sret buffer, a yasc non-escaping parameter, or memory reachable through a pointer. A memcpy/memmove helper with an immediate length writes only `[dst, dst+len)`.
4. A volatile access is an event: a load through a pointer, or of a writable symbol, returns 1.
5. A write to a vreg reaches S only if it is S's own vreg, or (for an aliasable S) a non-temp variable that is address-taken or has no live interval.
6. An opcode this switch does not list is a clobber.
7. Control flow writes no memory; the dataflow carries the copy across it.
8. A call's result is not written into D or S: a call may have a frame slot as its destination (`CALL f --> StackLoc`).

**Checked by.**

1. `source/opt/ssa/memory/copy_fwd.c:711-736`: destination width `w > 0 ? w : 4` (`cfw_width` at `:277`, `ir_opt_store_btype_size_bytes` at `source/opt/analysis/alias.c:16`: 1/2/4/8, else 0). NOTHING for a STRUCT with no CType (`cfw_width` returns -1, so only 4 bytes are counted); see Open.
2. `:567` (`ptr_like`) and `:569` (`ptr_frame`); `:720` `TCCIR_OP_TEMP` vreg test; `cfw_sym_rodata` (`:752`), set as `src.rodata` at `:1154`.
3. `:655-685` call branch; the copy-helper test is `cfw_copy_helper_align` (`:167`, names memcpy/memmove/__aeabi_memcpy*/__aeabi_memmove*), and `copy_len` is set only for such calls with an immediate length (`:1951-1956`). `:683` `cfw_yf_writes` for yasc facts.
4. `:637` volatile load test.
5. `:718` `vr == src->vr` (frame and symbol S carry `vr = -1`, `:1127`); `:720-722` the aliasable vreg rule.
6. `:708` `default: return 1`.
7. `:641-649` control flow returns 0; `cfw_block_clobbers` (`:1017`) and the dataflow consume it.
8. NOTHING. The call case (`:655-685`) returns on every path before the destination check at `:711-736`. `tcc_ir_put` (`source/ir/gen/put.c`,
   "Try to coalesce") makes such calls: it drops `slot <-- T [ASSIGN]` and gives the call the slot. Wrong code, see the report.

**Tried.**

- Three callers, all in this file (`:1021`, `:1192`, `:1243`); `grep -rn "cfw_clobbers("` finds no other.
- `/tmp/tinycc-review/cfw_clobbers/cfw_clobbers_1.c` to `_5.c` (writes through an aliasing pointer, through an escaped frame address, of 8
  bytes): right at every level, but they test nothing. `copy_fwd` changes none of them and `TCC_CFW_DBG=1` prints no copy. In 1, 2, 4
  and 5 the read of D is an operand of ADD or FADD (`CFA_READ`), which is never forwarded; in 3 it no longer reads the copy.
  Conditions 1 and 2 rest on the cited lines only.
- `/tmp/tinycc-review/cfw_verify/cfw_verify_15.c`, `_16.c`, `_20.c`: condition 8, `2 2` for `1 2` at -O1, -O2 and -Os.
- `_17.c`: the same with a `float` call result. Right, because the imaginary part is an ASSIGN of 0 into the slot, which `:711-736` sees.
- `_11.c` to `_14.c`, `_18.c`: the calls write the slot too, but no read is forwarded: D is copied word by word or read as a PARAM operand.
- `_6.c`, `_7.c`, `_10.c`: a write that starts below the copied range and reaches into it (union of a `_Complex` or a small struct with a
  struct behind a member). Right: the write is a memcpy with its whole length, or one STORE for each word.
- `_1.c` to `_5.c`: no use, no copy helper call was left at `copy_fwd`.
- `_8.c`, `_9.c`: the copy is there and the pass left it. In 8 the call results go through a TEMP and a STORE; in 9 the `_Complex float`
  result comes through the struct-return buffer, not as the call's destination.
- Nested functions (a write through the static chain): `ssa_opt_copy_fwd` (`:1871`) refuses functions with a chain or captures.
- Considered and withdrawn: a call with a frame copy destination returns early at `:665-667` without the `ptr_like` tail, so a pointer S into heap might look unclobbered. Refuted: only memcpy/memmove helpers with an immediate length take that branch, and they write only the destination range.

**Open.**

- A STRUCT destination with no CType gets width -1, then 4. If such a store can name more than 4 bytes it misses a clobber. Not reached by any program yet.
- POSTINC loads and stores fall to `default` (conservative), so they are not checked for precision. Not examined.
- The vreg rule (condition 5) assumes that a register local's vreg does not alias its frame bytes. The notes on `StackLoc` + vreg aliasing (fix `07e37e94cc`, `10bbb283d8`) were not re-read.
- `cfw_yf_writes` relies on facts this review did not read.
- `cfw_width` ignores `is_complex`: a `_Complex double` destination would count 8 of 16 bytes. The complex FADDs and stores seen were
  split into parts; whether another operation writes a whole complex value into a slot was not settled.
- verified: Claude Opus 5.5, 2026-12-03: need 8 was missing and is a bug; 3 claimed that a call writes only its arguments, sret buffer and what a
  pointer reaches; the five programs under Tried did not exercise the function, though the card said that the kill fired.

## `cfw_relay`

- hash: 3dbaebe820
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a constant-length copy `memcpy(&D, &S, len)` between two frame objects whose stores into S sit in the copy's block, it re-aims those stores (direct STORE, BLOCK_COPY, copy-helper dest PARAM, sret PARAM) at D and deletes the copy, provided S's bytes are dead after the copy.

**Needs.**
1. The copy's result is unused; the copy is non-volatile, or the front end marked it NONVOLATILE.
2. D and S are distinct, non-overlapping byte ranges inside frame objects (`d+len<=dhi`, `s+len<=shi`).
3. S never escaped (no address of it used other than as load/store base or copy-helper operand), so every access to its bytes is a recorded access.
4. Every non-padding byte of [s,s+len) is written by a movable store in the copy's block before the copy (so D's bytes all come from moved stores).
5. Each moved store is an exact write inside [s,s+len), of a movable shape (direct STORE/BLOCK_COPY, copy-helper PARAM0, sret PARAM0), non-volatile.
6. The new address keeps the alignment the old one had, and the copy-helper's alignment promise; STRUCT aux offset fits in int16.
7. No access to D bytes (read or write) between the earliest moved store and the copy.
8. No unseen access to D between them: after D may have escaped, no call/unknown load/store/asm there (except a memmove that is itself the moved write, which reads before writing).
9. No read of S's bytes between a moved store and the copy (a read of a byte not stored later in the window).
10. After the copy, S's bytes are never read before a write covering all of them, on any path (incl. loop back edges, other blocks).
11. Reads/writes before the earliest moved store are unaffected (same block, straight line).
12. Unmoved stores to S before the window stay writing S (harmless dead stores).
13. Accuracy of access records: every read/write of S and D is a recorded access with the true width.
14. Padding bytes of S need not reach D (C leaves them unspecified once a member is stored).

**Checked by.**
1. 1706 cfw_result_unused, 1710 volatile gate.
2. 1714-1715.
3. 1716 cfw_escaped (S's whole object); copy_fwd.c cfw_scan records escapes.
4. 1727-1735, 1757-1761, 1799, 1803 (`done`).
5. 1757 (range, !inexact), 1761 cfw_relay_slot (1655-1669 shapes, volatile at 1669).
6. 1653, 1660, 1673-1676, 1679-1680.
7. 1751 (overlap with D stops).
8. 1744, 1777-1787, desc map cfw_esc_map.
9. 1773-1774 (need[y]).
10. 1807-1841 (cover/rin/rout dataflow, per-read scan at 1827-1840).
11. NOTHING beyond block structure: scan range is [bstart, ci) so earlier code is untouched by construction; no line needed.
12. 1736-1799 (scan ends at done; earlier stores not examined).
13. caf_scan in cfw_scan (guessed width 4 for unknown widths, lines 494-497): NOTHING in this function; width underestimate for a read would hide an S read (see Open).
14. 1733-1735, 1759 plus frame.c tcc_ir_frame_padding_map: a design decision, not a guard.
8 (loop part). cfw_esc_map flow dataflow (cfw_esc_map 986-1005) carries escapes round back edges.

**Tried.**
- 13: reads of S/D via other shapes: all stayed "same"; unknown-width (`guessed`) operands are only llocal or void-size btypes and I found no source program that produces one reading S or D.
- 14: padding after memset+member stores is unspecified by C11 6.2.6.1p6; not attacked as a bug (pad1.c did not reach the function).
- 7, 9: out/a1.c b1.c b2.c c1.c (D read/written between, S read between): relay declines, outputs agree.
- 10: c2.c c3.c d1.c d2.c (read of S after the copy in block / later block / loop top): declines or applies correctly (d1 applied, covered by a full rewrite after the copy).
- 8: n1.c n2.c m1.c m2.c (D escaped via global, rd() between / after): declines or applies correctly (n2 applied, no read between).
- chains, two copies from one S, same-object copies, partial len: j1.c k1.c h1.c i1.c: same or missed.

**Open.**
- The memmove-as-moved-write path (lines 1777-1787, `last`) never ran: a program with memmove into S (n3-n6, m5, m6) was rejected earlier at 1717 (S escapes or shape). Not exercised.
- BLOCK_COPY moved writes (only produced from `block_copy_init`, a rodata image source): the pass ordering made it unreachable in my programs (declined at 1764).
- sret writes as moved stores (t7.c) declined at 1717 before the loop; not exercised.
- Stores at nonzero offsets are STORE_INDEXED at copy_fwd time, so relay only ever moves offset-0 direct STOREs and copy-helper/sret/BLOCK_COPY writes; cfw_relay_slot declines everything else.
- Padding (14) is by design; a program that memcmp()s D against a reference after member stores into S would differ at -O1+ but its result is unspecified in C.
- 2026-12-04 (Claude Opus 5.5): body changed (498b64a043 -> 3dbaebe820) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `cfw_scan`

- hash: 0417a78104
- status: draft
- report: none
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: fact

**Says.**  Records, for one instruction, every access it makes to frame bytes (load, read, write, by-value argument, copy-helper source/destination, struct-return buffer, escape of an address into an object) in `c->acc`, for the available-copies analysis of `ssa:copy_fwd`.

**Needs.**
1. Every read of a frame object's bytes by the instruction is recorded as a read kind (LOAD, LOAD_IDX, COPY_SRC, BYVAL, READ), with the whole width and at the instruction where it happens (the CALL for call arguments).
2. Every write to frame bytes the instruction makes is recorded as CFA_WRITE, and a width that is not known is not taken as smaller than it is (an inexact write must not count as covering).
3. Every use of an address into a frame object other than as load/store base or copy helper operand is recorded as CFA_ESCAPE, with the whole object, including uses through TEMP chains, phis and one-past-the-end arithmetic.
4. An address that is NOT recorded as an escape at its definition (`traced`) is fully classified at each of its uses: each use is a recorded access, an escape, or a copy-helper operand.
5. All operand slots of the instruction are looked at (dest, src1, src2, the fourth pool operand of MAC / INDEXED / SELECT), also on the early-return paths.
6. The result of a copy helper that is in use is an escape of the destination (the call returns D's address).
7. Operands that name frame bytes without being direct (llocal slots, is_param incoming stack words, complex or long double operands whose width is not the btype's) are either recorded exactly or cannot alias a copied object.
8. Accesses made by instructions that carry no operand for them (inline asm SValues, INIT_CHAIN_SLOT blocks, nested functions via the static chain, computed goto) are covered elsewhere.
9. A by-value argument of a copy-helper call or a yf (`view`) parameter that is assumed not to escape does not escape.

**Checked by.**
1. 459-466 (LOAD, exact width `cfw_width`), 486-498 (any other operand), 398-401 (BYVAL, width of the struct type), 393-396 (copy PARAM0/1), 440-446 (indexed). The call-time rule: `cfw_add(..., call, i, ...)` at 395, 400. A BYVAL through a TEMP is a READ at the PARAM. READ is a kind the rewrite leaves alone, so only a write to the object between PARAM and CALL would matter; that write comes from another argument and is unsequenced or indeterminately sequenced with the read. By reasoning, no line.
2. 435 (BLOCK_COPY), 427 (sret buffer, `sret_calls[id]` bytes), 449 (STORE_INDEXED), 395 (copy PARAM0), 416 (yf, inexact), 497 (generic dest: `is_dest && !llocal`) with `inexact` set at 498 (guessed width); `inexact` is used at 1072 and 1757. Call destination slot: recorded by 497; the kill is `cfw_clobbers` (known copy-fwd-ignores-call-result-in-slot.md, not in this function).
3. 386 (copy result), 396-401 skip the escape only for exact helper/byval roles, 451 (indexed store value), 457-458 (register-indexed: all operands), 500-501 (non-lval frame address operand, `cfw_escape_op` including the root object at 305-307), 504-506 (post-increment), 480-485 (a PHI use turns `traced` off, so the definition escapes), 436-437 (BLOCK_COPY with an unknown destination), 2016-2019 in the caller (asm objects).
4. 477-485 and 500 (`traced && k == 1` skips only src1 of the very instruction that defines a TEMP that `cfw_temp_frame_addr` resolves, one definition: 208; ADD/SUB in that form have an immediate src2, so nothing else is skipped) and the classification of each use at 486-502. No other use kinds than INSTR and PHI exist (ssa_opt.h:24).
5. 369-381: nops from `irop_config` plus the fourth pool operand for MAC, LOAD_INDEXED, STORE_INDEXED, SELECT. Early returns at 396, 401, 421, 428, 438: a FUNCPARAMVAL and a BLOCK_COPY have no further frame operand. Early returns at 453 and 465 (a frame-slot destination of LOAD / LOAD_INDEXED, a memory value of STORE_INDEXED): NOTHING here; the forms do not occur, see Tried.
6. 385-386 with `cfw_result_unused` (349-361: a non-VREG or lval dest counts as in use; unknown vinfo counts as in use).
7. NOTHING here. `cfw_frame_mem` returns -1 for llocal (270), so the llocal tests at 494-497 have no effect; the guessed width at 496 is still reached by other operands whose `cfw_width` is 0. `cfw_width` ignores `is_complex`; complex values are split into halves before the pass.
8. 1871 in the caller (`has_static_chain`, `captured_count`, nested functions: whole pass off), 2011 `goto out` on IJUMP (1910), asm: 2016-2019; setjmp, longjmp and other ops: the clobber side, 1616-1618, not this function.
9. 403-421 trusts `tcc_ir_yf_param` (not checked here); copy helpers: 393-396 take no escape on the argument, the call is the helper (`copy_len`, `cfw_copy_helper_align`, caller 1953-1962).

**Tried.**
- First reading: out/l1..l4.c, i1.c, wa/w1..w18.c, wa/x1.c, k/k1.c, k/p1.c, k/r1.c, c1.c, c2.c: all "same".
- 1 to 4, 6 (random): programs of 40 functions each, whole and partial copies between three locals and `*p`, in branches and loops, memset, by-value calls, writes through pointers, phi-chosen objects, reads of 1 to 8 bytes: out/s2_r1..r8.c (memcpy in the partial copies) and out/s2_r11..r22.c (memmove). 18 of 20 are "same"; a program runs about 65 of 90 lines.
  - out/s2_r6.c, f31: "hit", right with TCC_DISABLE_PASS=ssa:copy_fwd. Known: copy-fwd-forwards-copy-source-into-overlap.md (`memcpy(&c, &a, 32)` and then a copy from `c` into an overlapping part of `a`). The records are right, the rewrite is at fault.
  - out/s2_r16.c, f2 (alone in out/s2_r16f2.c): "hit", still wrong without ssa:copy_fwd, right with TCC_DISABLE_PASS=ssa:load_cse. Not this function: a halfword store answers the word read at the same offset. Least program: out/s2_wide_after_half.c ("hit", wrong also without load_cse). Same shape as load-cse-wide-load-after-byte-store.md, the new report of batch3/tcc_ir_opt_sl_forward__timed (byte store, halfword read).
- 1, 3, 5 (shapes): out/s2_shapes.c: ran 386 (helper result in use), 442-443 and 449-451 (constant-index frame forms), 484 (phi): "same".
- 1 (by value): out/s2_byval.c: `d = *p; f(d, g(p))` where g changes `*p`, a pointer chosen between two copies read by value, chains of array elements: "same".
- 7: out/s2_cplx.c: complex float and double members, copied and read by halves: "same".
- 5 (sweep): about 1700 corpus files at -O2, the IR after ssa:stack_deref_fold: no STORE_INDEXED whose value is a memory operand, no LOAD_INDEXED with a slot or dereferenced destination, no POSTINC form. So 440-453 skip no operand there.
- Coverage over 4058 corpus files at -O1 and -O2: 400-401 ran for 15 files, 426-428 for 49, 434-438 for 4, 442 for 56, 444-445 for 11, 449-451 for 52, 496 for 2 (902_escape_copy_call.c, 643_sret_claim_postfix.c). Never: 408-420 (yf) and 505-506 (POSTINC forms are made after this pass).

**Open.**
- 408-420 (yf parameter facts): needs a yasc program with `view` parameters; the judge takes only C.
- 5 at 453 and 465, and 7, hold by what the earlier passes leave, not by a line here. The sweep covers -O2 and 1700 files only.
- 434-438 and 496 ran only in corpus files whose output is compared by their own tests; no program of mine reaches them.

## `ssa_opt_copy_fwd`

- hash: e6dbfe4b14
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Finds `memcpy`/`memmove` calls with a constant length between frame objects, a pointer or a global, and sends every
later read of the copy's bytes to the copy's source when the copy is still valid on all paths there; it deletes the copy when no
read is left, and moves the stores that built a source object into the destination (relay). Returns the number of changes.

**Needs.**
1. The function has no static chain, captures, nested functions, `setjmp`-like calls or computed gotos.
2. The call is a copy helper by name, its length is a constant above 0, and its result is unused.
3. The destination D lies inside one frame object; a frame source S too.
4. D and S do not overlap (frame S); a pointer S cannot point into D.
5. In a function with volatile accesses the copy is one the front end marked non-volatile.
6. D's address has not escaped where the copy runs and where a read is forwarded.
7. On every path from the copy to the read, nothing wrote D or S: every writer is recognised (stores, copies, call results,
   calls, asm, post-increment ops, VLA ops), a pointer S is not redefined, a call cannot reach an unescaped frame S.
8. The CFG is complete: every jump, switch table entry and asm goto target is an edge.
9. Reads that a different write covered in full are the only ones skipped (REACHES); every other read the copy may reach is
   forwarded or keeps the copy.
10. The operand the read gets (S+k) is defined at the read: PARAM and CALL in one block, the ADD slots after PARAM1.
11. S+k is aligned for what the read assumes; a struct operand's offset fits 16 bits; volatile loads are not forwarded.
12. A forwarded copy source S+k..S+k+len2 does not overlap the destination of the copy that reads it.
13. Every access to a frame object is seen: all operands of every op, address arithmetic through TEMPs with one definition and
    no phi use, asm operands (escape everywhere).
14. Relay: S never escapes, nothing in the window touches D or reads unstored bytes of S, no read of S is reached from the copy
    afterwards, unseen accesses stop the window when D has escaped.

**Checked by.**
1. copy_fwd.c: ssa_opt_copy_fwd 1871-1873 (static chain, captured, nested, returns twice), 1911-1912 (IJUMP leaves).
2. cfw_copy_helper_align 167-184 (by name), 1950-1960 (length), cfw_result_unused 349-362 and cfw_copy 1117.
3. cfw_copy 1120-1121, 1133-1134.
4. cfw_copy 1135-1136 for a frame S; for a pointer S the escape of D: 1166 (`desc[ci]`).
5. cfw_copy 1129-1130; cfw_relay 1710-1711.
6. cfw_copy 1163-1167 and 1259-1261; `cfw_scan` 371-507 records escapes; `desc` = dataflow in cfw_esc_map.
7. cfw_clobbers 508-760 (one case per op, `default` returns 1); dataflow 1177-1222, per-read walk 1233-1247. Gap: a call whose
   result goes to a frame slot (known bug copy-fwd-ignores-call-result-in-slot.md); no program for a result into D was found.
8. cfw_build_cfg 842-931, block starts 1964-2005, `goto out` on IJUMP 1911.
9. cfw_mark_cover and the rf/rout facts 1183-1222, reads 1248-1266, escape+REACHES 1271-1283.
10. where_ok 1253-1254, slots 1289-1293, nadds 1349-1358.
11. cfw_src_aligned 822-829 used at 1315; 1336 (struct offset); volatile 1301-1305.
12. NOTHING. The reads loop and the rewrite at 1427-1435 never look at the reading copy's destination.
13. cfw_scan 371-507 (operands, indexed, post-inc, addr_arith/traced 470-485), asm 2016-2020, cfw_escape_op 288-307.
14. cfw_relay 1716-1730 (S not escaped, no overlap), window scan 1736-1790, cover/REACHES for S 1797-1832.

**Tried.**
- 7, call result into D: struct stores after `d = s` with calls returning int, long long (`__aeabi_ldivmod`), double
  conversions and `_Complex float`; none put the call's result straight into D's slot (h1.c, h2.c, h3.c).
- 7, call result into S: the known report's program, and a `u = t` variant (k1.c, k2.c): both are that bug.
- 6, 7, 9: random programs of 3 frame structs, `*P`, `*Q`, a global and a pointer variable; copies, partial memcpy, byte and
  word punning through memcpy, variable-index stores, loops, branches, by-value arguments, calls that escape: about 1500
  programs, 29% forwarded something, the only hit besides 12 is w228.c (still wrong with `ssa:copy_fwd` off: another pass).
- 8: switch, computed goto and loop shapes (i5.c to i8.c): same.
- Pointer and global sources with writes through other pointers, calls and loop-carried copies (g1.c to g14.c, c*.c): same
  or not forwarded.

**Open.**
- Relay (`cfw_relay`) was reached by the random programs but its moved stores were not examined one by one; only a few
  programs shaped like it.
- The `-fyasc-facts` branches (`yf_calls`, cfw_yf_writes, 407-421) were not run: they need yasc input.
- A pointer S with the overlap gap of number 12: no program judged (the hosts disagree on it).
- w228.c (a hit not due to this function) is in `out/fz/`: some other pass.
- 2026-12-04 (Claude Opus 5.5): `copy-fwd-forwards-copy-source-into-overlap.md` closed: fixed by 8ddd45aac9; its test 991_copy_fwd_overlap_source.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `cfw_copy`

- hash: 9d645c9d8a
- status: draft
- report: copy-fwd-ignores-call-result-in-slot.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a memcpy/memmove-helper CALL with constant length whose result is unused and whose destination D is a frame object, it moves the reads of D that the copy reaches to the source S (frame slot, pointer vreg, or global symbol) and deletes the copy when every read moved.

**Needs.**
1. The call's result is unused (memcpy returns D).
2. D is inside one frame object; S (frame) is inside one object and does not overlap D.
3. The copy is between non-volatile objects when the function has volatile accesses.
4. Where D's address may be out (escape), no unseen reader or writer is assumed absent: reads after the escape stay, the copy stays.
5. At each moved read, D's bytes are S's bytes on every path from the entry (AVAILABLE: nothing between may write D or S; S's vreg not redefined).
6. No other write put different bytes in D that the read could see (REACHES / cover).
7. Every read of D that the copy reaches is moved, else the copy stays.
8. The read lies inside [D, D+len); an indexed load's base too.
9. The operand's new address S+k is aligned for what the read assumes (helper alignment, LDM, LDRD, word).
10. S+k is defined where the read uses it (S's vreg, ADD temps in the copy's own PARAM/CALL slots, same block, before the read).
11. A forwarded copy source S+k..+len2 does not overlap that copy's destination (unless memmove).
12. No call or instruction writes D or S between, including through a call's result slot, sret buffers, a callee reaching an escaped frame object, a store through a pointer when S is a pointer or writable global.
13. Read-only symbols really are final (const, not weak/tentative, section not writable).
14. The dataflow converges (iteration guard) and unreachable or entry-less blocks do not count as available.
15. Narrow reads keep width and signedness; a struct operand's offset fits 16 bits.

**Checked by.**
1. 1117 cfw_result_unused (349-361)
2. 1121 (tcc_ir_frame_object_at, d+len > dhi), 1133, 1135 (S+len vs D, frame only)
3. 1129
4. 1166 (desc[ci]), 1259-1260 (escaped), 1271-1283
5. 1190-1222 dataflow; cfw_clobbers 560-737; 1243; 719 (vr == src->vr)
6. 1185 cfw_mark_cover; 1245-1249
7. 1260-1265, 1284, 1364-1371
8. 1257, 1260
9. 1315 cfw_src_aligned, 1301
10. 1253-1254 where_ok, 1291-1293 slots, 1350-1359
11. cfw_copy checks only copy 1 (1135): NOTHING for the second copy's destination (known bug copy-fwd-forwards-copy-source-into-overlap)
12. cfw_clobbers; a call's own destination slot: NOTHING (known bug copy-fwd-ignores-call-result-in-slot)
13. cfw_sym_rodata 752-769 (trusts const; writes through an alias or a cast are UB)
14. 1199 guard 4*nb+8, 1204 (b > 0 and a predecessor), 1198 reach
15. 1325-1327, 1336, cfw_src_mem 796-799

**Tried.**
- Known-bug items 11 and 12: not rerun; they match the two docs/bugs reports above.
- 1: results used: not tried (guarded at 1117 by use_count).
- 4: loop-carried and conditional clobbers of S/D (e1-e4, f1-f4, d1-d4, l1-l4): all "same"; the reads are kept (never forwarded), cfw_clobbers and AVAILABLE hold.
- 5/12: S pointer param, later store through an alias pointer, p++, &p passed to a callee, call that writes a global S, direct store to a global S, variable-index store into frame S (a2, b2, b3, c2, g1, g2, g4, h6, j2-j4, k1-k2): "same", no wrong code.
- 9: unaligned pointer source (h2, h5), 11-byte struct, mixed width/sign struct (h1, k1, k3): "same".
- 13: const global as source, writable global with a call between (k1, k2): "same".
- 14: loops with unknown trip count, copy in one arm or in a loop body with a zero-trip path, switch arms (f4, l1-l4): "same".
- indirect goto (b1): the function was not processed by the pass at all ("missed").
- Forwarding to a pointer source was reached only with the helper name __aeabi_memcpy4 (copy_align 4) in j1-j4 (coverage "missed" for them, because the instrumented compiler did not run the function; IR dump shows loads moved to P0).

**Open.**
- Conditions 11 and 12 are known bugs, not re-judged.
- Pointer-source forwarding with k != 0 (ADD slots 1349-1359, 1392-1401) was hardly exercised: plain memcpy has align 1, so reads needing 4 bytes are kept. Only a direct __aeabi_memcpy4 call (or other word-aligned helper) gets there; judge coverage for it showed nothing.
- cfw_sym_rodata: trust in "const" only; a const object written through an alias attribute was not tried (UB).
- Condition 14 (iteration guard 4*nb+8 vs at most 5 flips per block): argued by hand, no program with a long reverse-ordered chain was built.
- Weak: most programs only reached the straight-line and "kept" paths; the multi-block forwarding path (1207-1220 with a real rewrite) ran for few programs.
- 2026-12-04 (Claude Opus 5.5): body changed (9713f5983b -> 9d645c9d8a) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); 8ddd45aac9 (before it): a copy that reads D as its source keeps its source when its own destination overlaps S+k (copy-fwd-forwards-copy-source-into-overlap, closed).
- 2026-12-04 (Claude Opus 5.5): `copy-fwd-forwards-copy-source-into-overlap.md` closed: fixed by 8ddd45aac9; its test 991_copy_fwd_overlap_source.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `cfw_add`

- hash: 62e5dcce62
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Appends an access record, growing the array when full, with its base initialized to `lo` and no flags set.

**Needs.**  None beyond the types.

**Checked by.**  Lines 156-161.

**Tried.**  None; no deciding condition.

**Open.**  Nothing.

## `cfw_copy_helper_align`

- hash: 3a12675dd9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Returns 1, 4, or 8 for a recognized library copy helper and 0 for anything else.

**Needs.**  None beyond the types.

**Checked by.**  The symbol/name tests at lines 173-179 and suffix mapping at lines 180-183.

**Tried.**  `successful_forward_large.c` and the overlap programs exercised recognized helpers; judged `same`.

**Open.**  Nothing.

## `cfw_direct_frame`

- hash: 984c0bee0c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Recognizes a direct local `STACKOFF` with no vreg or parameter slot and returns its byte offset.

**Needs.**  None beyond the types.

**Checked by.**  Lines 189-192; a negative answer is conservative.

**Tried.**  None; no deciding condition beyond the operand-shape predicate.

**Open.**  Nothing.

## `cfw_temp_frame_addr_root`

- hash: b661aca2e3
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Resolves a bounded chain of single-definition TEMP assignments and constant pointer arithmetic to a direct frame offset, optionally retaining the original root offset.

**Needs.**  
1. Every hop must be a TEMP with exactly one known definition.
2. The chain must contain only direct frame addresses, non-memory TEMP copies, LEA/ASSIGN, and ADD/SUB of plain 32-bit immediates.
3. The returned root must be the direct frame offset before accumulated arithmetic, while `off` includes it.

**Checked by.**  
1. Lines 205-209.
2. Lines 213-222 and 223-232; the 16-hop limit is at lines 203 and 234.
3. Lines 219 and 223-228.

**Tried.**  `successful_forward_large.c` exercised direct and derived frame addresses and was judged `same`.

**Open.**  Nothing.

## `cfw_temp_frame_addr`

- hash: 5eb75f7159
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Resolves a TEMP frame address without requesting its root.

**Needs.**  None beyond the types.

**Checked by.**  Delegates to `cfw_temp_frame_addr_root` at line 239.

**Tried.**  Covered through the successful forwarding programs; no separate unchecked condition.

**Open.**  Nothing.

## `cfw_frame_addr_root`

- hash: 7262a1d972
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Resolves either a direct frame address or an address-valued TEMP to its current offset and original root.

**Needs.**  
1. Memory operands and long-local operands must not be treated as addresses.
2. A direct operand's root equals its offset.
3. Indirect operands must be vregs whose complete definition chain satisfies `cfw_temp_frame_addr_root`.

**Checked by.**  
1. Line 245.
2. Lines 247-251.
3. Line 253 and `cfw_temp_frame_addr_root`:205-232.

**Tried.**  `successful_forward_large.c` exercised frame, pointer, and by-value address forms; judged `same`.

**Open.**  Nothing.

## `cfw_frame_addr`

- hash: c8a4a062d8
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Resolves an address-valued operand to a frame offset without returning the root.

**Needs.**  None beyond the types.

**Checked by.**  Delegates to `cfw_frame_addr_root` at line 258.

**Tried.**  Covered through the successful forwarding programs; no separate unchecked condition.

**Open.**  Nothing.

## `cfw_frame_mem`

- hash: c47f7cbb61
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Classifies an operand as non-memory (0), a placed direct frame access (1), or memory whose frame location cannot be proven (-1), returning the offset when placed.

**Needs.**  
1. Only lvalues or long-local operands enter memory classification.
2. A direct result requires a local, non-parameter `STACKOFF` without a vreg; a direct long-local remains unplaceable.
3. A TEMP result requires an lvalue TEMP whose address chain resolves; every other memory form is conservatively unplaceable.

**Checked by.**  
1. Lines 265-266.
2. Lines 267-270.
3. Lines 272-274 and `cfw_temp_frame_addr`.

**Tried.**  `successful_forward_large.c` and `used_copy_result_large.c` exercised frame accesses and were judged `same`.

**Open.**  Nothing.

## `cfw_width`

- hash: 96276cad18
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Returns a struct operand's type size, or the scalar store width, with -1 for an unavailable struct type.

**Needs.**  None beyond the types.

**Checked by.**  Lines 279-285.

**Tried.**  None; a width lookup with no independent deciding condition.

**Open.**  Nothing.

## `cfw_escape`

- hash: 00dc86dc56
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Records an escape for the whole frame object containing an offset, or for a one-byte fallback interval when no object is known.

**Needs.**  None beyond the types and the IR frame map's object extents.

**Checked by.**  Lines 291-293.

**Tried.**  Successful pointer and overlap forwarding programs were judged `same`.

**Open.**  The one-byte fallback for an offset absent from the frame map was not separately exercised.

## `cfw_escape_op`

- hash: 0c50c95059
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Marks both the frame object named by a derived address and, when distinct and not already covered, the object from which that address was derived as escaped.

**Needs.**  
1. Only resolvable frame addresses are handled here.
2. Both the addressed object and the root object must be escaped when arithmetic can separate them.

**Checked by.**  
1. Lines 301-303.
2. Lines 304-307, including the containment test that avoids a duplicate root escape.

**Tried.**  `incoming_pointer.c`, `successful_forward_large.c`, and overlap programs were judged `same`.

**Open.**  Nothing.

## `cfw_indexed_frame`

- hash: 8ebde3549b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Recognizes a constant-index load or store through a resolvable frame base and computes the half-open byte range it accesses.

**Needs.**  
1. The opcode, base, index, and scale must have the expected non-memory immediate/address forms.
2. Scale must be 0 through 3 and the accessed scalar width positive.
3. Computing `base + (index << scale)` and the upper endpoint must not overflow or invoke signed-left-shift undefined behavior in the compiler.

**Checked by.**  
1. Lines 317-324.
2. Lines 325-328.
3. NOTHING: lines 329-330 perform unchecked signed arithmetic, including a left shift of a possibly negative index.

**Tried.**  `indexed_negative.c` was judged `same`, but its coverage did not reach the successful indexed-access arithmetic, so it did not falsify condition 3.

**Open.**  Negative-index and signed-overflow paths at lines 329-330 remain unexercised; no miscompile is confirmed. Widened arithmetic, or multiplication after suitable range checks, would avoid the doubtful shift.

## `cfw_block_copy_frame`

- hash: 7b18d0f46a
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Recognizes a `BLOCK_COPY` writing a direct frame destination with a positive immediate size and returns its byte range.

**Needs.**  
1. The destination must be a direct frame operand.
2. The size must be a positive 32-bit immediate.

**Checked by.**  
1. Line 341 and `cfw_direct_frame`:189-192.
2. Line 341; the range is formed at line 343.

**Tried.**  No targeted program dynamically exercised this helper.

**Open.**  Static review only; the successful `BLOCK_COPY` path was not covered.

## `cfw_result_unused`

- hash: 64343b6cb5
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Reports whether a copy call has no live returned destination pointer, treating non-value calls and absent results as unused and unknown result forms as used.

**Needs.**  
1. Only `FUNCCALLVAL` can carry a copy result, and an absent result is unused.
2. A result stored outside a plain non-lvalue vreg must conservatively count as used.
3. A plain vreg result is unused only when its SSA use count is known to be zero.

**Checked by.**  
1. Lines 352-356.
2. Lines 357-358.
3. Lines 359-360, including the null `vi` check.

**Tried.**  `used_copy_result_large.c` reached the used-result logic and was judged `same`; `successful_forward.c` covered unused-result forwarding.

**Open.**  The judged hit in `used_copy_result.c` is the same missing result-use condition in the separate `memmove_global_load_fwd` pass, not a failure of this helper; see `memmove-global-fwd-ignores-call-result.md`.

## `cfw_overlaps`

- hash: 8e30e2b3ad
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Tests whether two half-open byte intervals overlap.

**Needs.**  None beyond the types.

**Checked by.**  Line 524.

**Tried.**  Overlap programs were judged `same`.

**Open.**  Nothing.

## `cfw_escaped`

- hash: 9a6b4494b6
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Reports whether any recorded escape interval overlaps a queried byte range.

**Needs.**  
1. Every access record must be considered, but only `CFA_ESCAPE` records count.
2. Overlap must use half-open interval semantics.

**Checked by.**  
1. Lines 529-531.
2. Line 530 via `cfw_overlaps`:524.

**Tried.**  `incoming_pointer.c`, `copy_source_clash.c`, and the overlap programs were judged `same`.

**Open.**  Completeness and timing of escape records are established by the scan and its callers, not by this predicate; no separate failure was found.

## `cfw_yf_writes`

- hash: 08e60048b3
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Reports whether a call's writable, non-escaping frame-address parameters can write the destination or a frame source.

**Needs.**  
1. All parameter instructions linked to the call, including those in other blocks, must be visited.
2. Only valid non-readonly lifetime-fact parameters with non-lvalue resolvable frame addresses count.
3. The containing frame object, or a conservative fallback interval, must be compared against both destination and source ranges.

**Checked by.**  
1. Lines 543-544; `cfw_clobbers`:683 calls this only when lifetime facts exist.
2. Lines 547-550.
3. Lines 552-555.

**Tried.**  No targeted `-fyasc-facts` program dynamically exercised this helper.

**Open.**  Static review only; cross-block parameter-chain and writable-parameter cases were not covered.

## `cfw_sym_at`

- hash: 66893d2496
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Creates a symbol-reference pool entry with the same symbol and flags and an addend advanced by `k`.

**Needs.**  None beyond the types.

**Checked by.**  Lines 743-744; copying the pool entry before insertion avoids reallocation invalidation.

**Tried.**  `successful_forward_large.c` exercised symbol-source forwarding and was judged `same`.

**Open.**  Nothing.

## `cfw_sym_rodata`

- hash: 898bf55caf
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Reports whether a symbol denotes final read-only data whose bytes cannot be replaced or written through defined C behavior.

**Needs.**  
1. The symbol must exist and be neither tentative, weak, nor volatile.
2. After unwrapping arrays, the object type must be const and nonvolatile.
3. Its ELF definition and section must exist, be non-weak, and be nonwritable.

**Checked by.**  
1. Lines 754-757.
2. Lines 758-762, with array traversal bounded at 16 levels.
3. Lines 763-768, including section-index bounds and both compiler/ELF weak checks.

**Tried.**  `symbol_sources.c` and `successful_forward_large.c` exercised const-symbol forwarding and were judged `same`.

**Open.**  Nothing.

## `cfw_src_mem`

- hash: 311c6a71fa
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Constructs an lvalue operand reading at offset `k` into a symbol, frame, or pointer source while preserving the original access type and flags.

**Needs.**  
1. The address form and byte displacement must match the selected source kind.
2. Struct operands must retain their type metadata and correct auxiliary offset.
3. Scalar signedness/complex flags must survive, and destination-derived alignment guarantees must not leak to the replacement.

**Checked by.**  
1. Lines 775-795, with `cfw_sym_at` preserving symbol addends and flags.
2. Lines 780-784 and 790-794.
3. Lines 796-799, especially clearing `IROP_AUX_ALIGN4_OK`.

**Tried.**  `successful_forward_large.c` covered symbol, frame, pointer, and by-value replacement operands and was judged `same`.

**Open.**  Nothing.

## `cfw_set_operand`

- hash: 19886cfa02
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Replaces one operand-pool slot belonging to an instruction.

**Needs.**  None beyond the types.

**Checked by.**  Line 805.

**Tried.**  Successful forwarding programs exercised the rewrite and were judged `same`.

**Open.**  Nothing.

## `cfw_frame_align`

- hash: 921551053e
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Computes the largest power of two up to 8 that divides a frame offset.

**Needs.**  None beyond the types.

**Checked by.**  Lines 811-814.

**Tried.**  `successful_forward_large.c` exercised aligned frame-source forwarding and was judged `same`.

**Open.**  Nothing.

## `cfw_src_aligned`

- hash: e7c8af6f91
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Checks whether a source at displacement `k` meets the replacement read's alignment requirement.

**Needs.**  
1. Byte-aligned reads need no further condition.
2. Frame sources must use the absolute frame offset's alignment.
3. Symbol/pointer sources must have both sufficient base alignment and a displacement divisible by the requirement.
4. `req` must be one of the caller's meaningful power-of-two requirements.

**Checked by.**  
1. Lines 824-825.
2. Lines 826-827 via `cfw_frame_align`.
3. Line 828.
4. `copy_fwd.c`: the requirement selection and both calls at lines 1345-1353.

**Tried.**  `successful_forward_large.c` and `overlap_memcpy_large.c`/`overlap_memmove_large.c` were judged `same`.

**Open.**  Nothing.

## `cfw_add_edge`

- hash: 8fcc2a2bec
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Counts a CFG predecessor during pass 0 and appends it to the destination's list during pass 1.

**Needs.**  None beyond the types and the caller's two-pass array/counter protocol.

**Checked by.**  Lines 836-839; callers filter instruction targets to valid blocks before calling.

**Tried.**  `successful_forward_large.c` exercised cross-branch forwarding and was judged `same`.

**Open.**  Nothing.

## `cfw_block_clobbers`

- hash: 5998162d39
- status: draft
- report: memmove-global-fwd-ignores-call-result.md
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Reports whether any live instruction in a block can clobber the tracked destination range or source.

**Needs.**  
1. Every non-NOP instruction in exactly the block's instruction interval must be delegated to `cfw_clobbers`.
2. `cfw_clobbers` must also recognize a call result written directly into destination or source memory.

**Checked by.**  
1. Lines 1019-1022.
2. NOTHING in `cfw_clobbers`: its call cases return before the destination-memory check; this is the open report.

**Tried.**  Did not reproduce the open report. `successful_forward_large.c` exercised block clobber analysis across branches and was judged `same`.

**Open.**  `memmove-global-fwd-ignores-call-result.md` remains the known call-destination hole.

## `cfw_at_cmp`

- hash: 76d2d7eef4
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Orders write records by instruction position and then by access-array index without subtraction overflow.

**Needs.**  None beyond the types.

**Checked by.**  Lines 1034-1036.

**Tried.**  Exercised as part of coverage processing in successful forwarding programs; no independent deciding condition.

**Open.**  Nothing.

## `cfw_padding`

- hash: a2bc620fd3
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Allocates and returns the containing frame object's padding map and base offset, or NULL if the object/map is unknown.

**Needs.**  None beyond the types.

**Checked by.**  Lines 1044-1053, including freeing a failed map.

**Tried.**  None; a lookup/constructor with conservative NULL behavior.

**Open.**  Nothing.

## `cfw_mark_cover`

- hash: 3e9ca9d0ab
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Marks instructions by which exact non-NOP writes have covered every non-padding destination byte, separately for each block and for the post-copy segment, and clears the corresponding reaches-forward state.

**Needs.**  
1. Only exact, overlapping writes other than the copy itself and still live in the IR may contribute.
2. Writes must be processed in instruction order, restarting byte coverage at each block or pre/post-copy segment boundary.
3. Overlapping writes must be clipped and each byte counted once, with padding excluded from the required count.
4. `cover` and `rf` may be changed only when all required bytes are covered, and only the appropriate block states cleared.

**Checked by.**  
1. Lines 1069-1074.
2. Lines 1076-1077 (`cfw_at_cmp`:1034-1036) and 1083-1091.
3. Lines 1089-1098 and `cfw_padding`:1044-1053.
4. Lines 1099-1104.

**Tried.**  Judged programs did not reach a completed-cover path; no dynamic claim for that path.

**Open.**  The completed-cover loop, multiple overlapping writes, and padding-only completion remain dynamically unexercised; static review only.

## `cfw_copy_src_clash`

- hash: d32749d7cd
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Decides whether forwarding into a later copy helper's source could make that helper overwrite its own source or otherwise invalidate the forwarded read.

**Needs.**  
1. `memmove` overlap is defined and needs no clash rejection; missing destination metadata is conservative.
2. A known frame destination must be compared exactly with a frame source, treated as disjoint from a symbol source, and checked against escapes for a pointer source.
3. An unknown destination must be rejected for writable symbols and for frame/pointer sources whenever the relevant memory may be reached.

**Checked by.**  
1. Lines 1122-1125.
2. Lines 1126-1136, using `cfw_escaped` for pointer sources.
3. Lines 1138-1139.

**Tried.**  `copy_source_clash.c` was judged `same` and reached 11 of 17 counted lines; `overlap_memcpy.c` and `overlap_memmove.c` were also judged `same`.

**Open.**  Not every destination/source branch was covered; the large overlap variants did not enter this helper, so overlap-path coverage is not complete.

## `cfw_incoming_ptr`

- hash: b12740ee22
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-06
- kind: fact

**Says.**  Recognizes an incoming parameter pointer that cannot designate the current frame because its parameter vreg is never redefined or address-taken.

**Needs.**  
1. The operand must be a plain nonlocal/non-long-local vreg of `PARAM` type.
2. The lazy scan must record every parameter-vreg definition, including both postincrement definitions and ordinary destinations while excluding indexed-store bases.
3. The parameter position must be valid, unrecorded as redefined, and have a live interval showing no taken address.

**Checked by.**  
1. Lines 1515-1518.
2. Lines 1520-1547, especially 1530-1545; NOPs are skipped.
3. Lines 1549-1550.

**Tried.**  `incoming_pointer.c` was judged `same`, but did not dynamically exercise this helper.

**Open.**  Static review only for the lazy redefinition scan and `addrtaken` rejection; no dedicated successful path was covered.

## `cfw_build_cfg`

- hash: c0f1ec7039
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Builds the predecessor lists of copy_fwd's basic blocks from their terminators (jump, asm goto, switch table, fall-through) and marks the blocks reachable from block 0.

**Needs.**
1. Every way into a block is a predecessor edge: jump and jumpif targets, asm goto labels, every switch-table target and default, fall-through.
2. Every block-ending op has the right fall-through: none after JUMP, RETURN*, TRAP; one after JUMPIF, SWITCH_TABLE and asm goto.
3. A computed-goto label (IJUMP target) gets no unseen entry.
4. Blocks start where the edges point: every target is a block start, so `block_of[target]` is the target's own block.
5. A switch whose table id is invalid or unknown gets edges from every table.
6. The two passes (count, then fill) give the same counts, so pred/pred_at are sized exactly.
7. A block reachable only through a hidden entry is not wrongly marked unreachable.
8. The terminator is the last instruction of its block (`bstart[b+1]-1`).

**Checked by.**
1. 878-880 (jump), 884-886 (asm goto), 892-902 (switch). `tcc_ir_asm_goto_target` stops at the first unresolved label.
2. 874 and 908 (no fall), 870 and 914 (fall); 891 gives the switch a fall edge, which is extra and safe.
3. copy_fwd.c:1950 `goto out` on TCCIR_OP_IJUMP, before this function runs (caller, not here).
4. copy_fwd.c:2010-2044 (caller): block_start for the jump, asm and switch-table targets.
5. 894-895.
6. 852-866 plus `cfw_add_edge`. The pass-0 and pass-1 loops are identical, so the counts agree.
7. Reachability starts at block 0 only. All other entries are edges (1) or IJUMP, which bails.
8. copy_fwd.c:2023 and 2030 start a new block after every terminator.

**Tried.**
- b1.c: a switch (jump table or compare chain) with a struct copy, mutations after the copy in some cases. same, 60 of 66 lines.
- b2.c: a goto that skips a mutation inside a loop, two paths to the join label. same, 48 of 66.
- b3.c: an asm goto (ARM) with a struct copy before it. same, 53 of 66.
- No new bug found. Known reports are in other functions of the file and were not reproduced.

**Open.**  Weak: 3 programs, and the asm goto path ran in only one. Not run: a switch with an unknown table id (lines 894-895), an asm goto with several labels, an asm goto whose label resolves to -1 midway (the loop stops, so later labels get no edge; copy_fwd.c:2026 does the same, so it is consistent). SETJMP re-entry is handled elsewhere (copy_fwd.c:1654), not checked here.

## `cfw_addr_known`

- hash: bc9f5fdb74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if an address operand is a frame address (direct StackLoc or a single-def TEMP chain of ASSIGN/LEA/ADD/SUB imm to one) or a never-redefined, non-address-taken incoming pointer parameter value; otherwise 0.

**Needs.**
1. A frame address result is a true frame address (no lval, no llocal, single definition across the chain, offset arithmetic exact).
2. An incoming pointer is the parameter's value itself (not an lval load of it): `!op.is_lval`, tag VREG, PARAM type.
3. The parameter is never redefined anywhere in the function (dest of any op, both vregs of LOAD/STORE_POSTINC; STORE_INDEXED's dest is a base, not a def).
4. The parameter's slot is not address-taken, so nothing can overwrite it through a pointer.
5. The redefinition table is valid for the whole pass (computed once at first use over c->n instructions; later rewrites by copy/relay add no param def).
6. The pointer from the caller cannot point into this frame's objects (caller made it earlier; recursion gives a different frame).
7. Missing live interval or out-of-range position gives 0 (safe side).

**Checked by.**
1. copy_fwd.c:245-253, 205-222 (lval/llocal/def_total==1/op whitelist); chain limited to 16 hops (233).
2. copy_fwd.c:1516-1517, 1557.
3. copy_fwd.c:1526-1547 (dest-defining ops, POSTINC both vregs).
4. copy_fwd.c:1550 (li->addrtaken).
5. NOTHING (cache built once at 1520; no invalidation after cfw_copy/cfw_relay rewrites).
6. NOTHING (argued by calling convention; no line in the function).
7. copy_fwd.c:1550 (`pos < nparam`, `li`).

**Tried.**
5. d1.c, c1.c in out/: relay with a memcpy to an incoming pointer between writes to S and the copy into an escaped D, with the parameter redefined (`q = gp`) and not. All "missed": cfw_relay never reached the touches_unknown call.
6. same programs; nothing to show.
- v1.c (added by the verifier): no volatile access in the function (the `struct S *volatile gp` of c1/d1 makes cfw_relay return early at its func_has_volatile_access test), D escapes through a call, S filled in the copy's block, memcpy(q, ...) / memcpy(q, gp, ...) between the stores and the copy: same, 2 of 2 lines of cfw_addr_known ran.

**Open.**  Only v1.c (verifier) reaches the function, through cfw_touches_unknown (line 1574). c1/d1 did not, because cfw_relay returns early when the function has a volatile access (`gp` is a volatile pointer). Conditions 5 and 6 are attacked by v1.c, not guarded. Not examined: the paths where a copy helper is a memmove (1815), and a redefinition of the parameter by an op with a second def not in the POSTINC list (inline asm outputs, calls with sret).

## `cfw_esc_map`

- hash: e4887346cc
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a per-instruction byte map (or `NULL` if none) marking every instruction reachable from an escape of frame object `[lo, hi)`.

**Needs.**
1. `c->acc` records every `CFA_ESCAPE` overlapping `[lo, hi)` (at `at >= 0`, or `at < 0` when named outside IR operands such as inline asm).
2. `c->pred` / `c->bstart` / `c->nb` accurately represent all control-flow edges of the function (no unenumerated edges).
3. Cache eviction of `c->esc_map` (size `CFW_ESC_MAPS = 8`) never frees a map still held by an active caller.

**Checked by.**
1. `copy_fwd.c:943-964, 973-981` and `cfw_scan` (`copy_fwd.c:364-507`) + `tcc_ir_asm_frame_ref` (`copy_fwd.c:2057`).
2. `copy_fwd.c:986-999` over `c->pred`, with `ssa_opt_copy_fwd` (`copy_fwd.c:1950`) bailing out on `TCCIR_OP_IJUMP` and `cfw_build_cfg` (`copy_fwd.c:842-916`) handling `JUMP`, `JUMPIF`, `SWITCH_TABLE`, and `asm goto` (`tcc_ir_asm_goto_target`).
3. `copy_fwd.c:968-972`; `cfw_copy` and `cfw_relay` hold at most 2 maps at once (destination and frame source) and make no nested `cfw_esc_map` calls.

**Tried.**  `out/cfw_test2.c` (`same`, 53/57 lines); `out/cfw_relay_cover2.c` (`same`, 53/57 lines).

**Open.**  Lines 961 and 975-976 (`any == 2` for `at < 0` inline asm ref on an anonymous frame slot) were not reached because inline asm `"m"(d)` prevented `cfw_copy` from matching `d`.

## `cfw_touches_unknown`

- hash: e010d6ecd6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if instruction `i` may read or write a frame object through a pointer, call, inline asm, or unmodeled opcode rather than through `c->acc`.

**Needs.**
1. Every opcode not proven memory-safe or frame-only returns 1 (calls except known-address copy helpers, inline asm, post-inc, unknown `BLOCK_COPY` / indexed accesses, unknown opcodes).
2. Any lvalue/`llocal` operand of a whitelisted opcode that is not a resolved frame access (`cfw_frame_mem == 1`), variable home (`STACKOFF` with `vreg >= 0`), or unmodified non-address-taken incoming pointer parameter (`cfw_incoming_ptr`) returns 1.
3. `cfw_incoming_ptr` guarantees the `PARAM` cannot alias a local frame object of the current function and is never redefined.

**Checked by.**
1. `copy_fwd.c:1568-1658` (`default: return 1;`). Note early returns at `1573-1575` (copy helper `FUNCCALL*`) and `1584` (`LOAD_INDEXED`/`STORE_INDEXED`) do not inspect `dest` of `FUNCCALLVAL`, though `FUNCCALLVAL` dest is not `is_lval` and `cfw_relay` rejects `D` write overlap via `c->acc`.
2. `copy_fwd.c:1659-1681` checks `dest`, `src1`, `src2`, and MAC/`SELECT` 4th operand.
3. `copy_fwd.c:1513-1551` checks `TCCIR_VREG_TYPE_PARAM`, `!c->param_redef[pos]`, and `!li->addrtaken`.

**Tried.**  `out/cfw_test2.c` (`same`, 22/36 lines, including `cfw_incoming_ptr` store across escaped `D`).

**Open.**  Early-return paths (`1573-1575`, `1580-1584`, `1656-1657`) and `MAC`/`SELECT` slot 3 (`1669-1670`) were not exercised in `cfw_relay` (`cfw_test2.c` exercised the straight-line and `cfw_incoming_ptr` paths).

## `cfw_relay_slot`

- hash: 0ecb740014
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Validates moving a frame write at `from` to destination frame offset `to` (checking alignment, volatile, and offset limits) and builds the rewritten operand `*out` and its slot index.

**Needs.**
1. `to` has at least the alignment of `from` (and for a copy helper, at least `c->copy_align[call]`).
2. For `FUNCPARAMVAL`: `pidx == 0` and the call is either a copy helper (`copy_len > 0`) or struct-return (`sret_param`).
3. For `STORE`/`BLOCK_COPY`: `x->at == x->insn`, direct non-volatile non-`llocal` frame access at `from`, `to` fits `int16_t` when `IROP_BTYPE_STRUCT`, and `IROP_AUX_ALIGN4_OK` is cleared if `to & 3`.

**Checked by.**
1. `copy_fwd.c:1691-1692, 1698-1699` (`cfw_frame_align`).
2. `copy_fwd.c:1693-1702` (`pidx == 0`, `copy_len > 0 || sret_param == x->insn`).
3. `copy_fwd.c:1703-1720` (`cfw_direct_frame`, `off == from`, `!irop_is_llocal`, `!tcc_ir_access_is_volatile`, `[-32768, 32767]` check, `to & 3` clears `IROP_AUX_ALIGN4_OK`).

**Tried.**  `out/cfw_relay_cover.c` (`same`, 11/27 lines, `sret_param` path 1693-1701); `out/cfw_test2.c` (`same`, 7/27 lines); `out/cfw_relay_cover2.c` (`same`, 5/27 lines).

**Open.**  Lines 1703-1720 (`STORE`/`BLOCK_COPY` relay path) were not reached because `mem_inline` or alignment mismatch prevented `cfw_relay` from reaching them on the tested shapes.
