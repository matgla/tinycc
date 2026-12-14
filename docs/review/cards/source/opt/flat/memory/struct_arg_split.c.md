# source/opt/flat/memory/struct_arg_split.c

## `tcc_ir_opt_struct_arg_split`

- hash: 0e0614a9e5
- status: draft
- report: sas-ijmp-label-not-an-entry.md, sas-value-redefined-before-call.md, cprop-load-redundant-over-store-through-param-address.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Under -O1 and up, a by-value struct argument (4, 8, 12 or 16 bytes, alignment <= 4, no VFP candidate) whose every word was written by a
32-bit store of a plain value in the PARAM's own basic block becomes one scalar PARAM per word fed with the stored values; the slot's stores are
deleted when no other instruction reads the slot, and the later PARAMs and the CALL's argc are renumbered. Returns the number of arguments rewritten.
It only has something to do under hard float: with soft float SRA has already removed the slot (every program below carries
`#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")`).

**Needs.**
1. Control enters the code between a word's store and the PARAM only by fall-through: every other entry (jump, jumpif, switch table, `goto *p` label) is known; no asm, returns-twice, nonlocal goto, static chain.
2. The PARAM itself (and the instruction after it) is not a jump target.
3. The slot's frame object never has its address taken, is never accessed with an unknown or out-of-object extent, and is never written by an op other than STORE.
4. Each word is written by the nearest preceding write, which is a 32-bit INT32 STORE of exactly that word in the same basic block; any other overlapping write (partial, wide, struct, call result) rejects.
5. The stored value is a plain INT32 vreg, constant or symbol address (not an lval, not narrow, not complex).
6. A stored vreg is not redefined between its store and the PARAM.
7. A stored vreg is not redefined between the PARAM and its CALL (a PARAM's source is read when the call is lowered; the front end emits a PARAM before the later arguments are evaluated).
8. Nothing writes the slot's bytes between the PARAM and the CALL.
9. The CALL found is the PARAM's own call (call id), exists, and the PARAM is not volatile.
10. The argument is passed as a row of words: size 4/8/12/16, AAPCS and C alignment <= 4, not an HFA / _Complex, and the call has no float/double/HFA/_Complex argument under hard float (AAPCS C.5).
11. The stores are deleted only when every read of the object is a converted argument, and volatile stores are kept.
12. The renumbering is right: later PARAM indices move up by the words gained, argc grows, inserted instructions shift the pending candidates' CALL indices, jump targets and labels move with the insertion.
13. The new argc fits the encoding.

**Checked by.**
1. NOTHING for `goto *p` / `&&label` entries (is_jump_target is only set by JUMP/JUMPIF; scan lines 368-389 do not see IJMP). Other entries: 356-357 (asm, returns twice, nonlocal, chain), 463-464 (static chain, nested functions), 372-389 (is_jump_target, JUMP/JUMPIF, switch table targets and default), 307-308 and 317-318 (walk stops at a branch, return, no-fallthrough, or a target).
2. 491 (`!s.target[i] && !s.target[i + 1]`).
3. 412-425 (non-lval frame operand = escaped, unknown extent = opaque, non-STORE dest = opaque), 490 and 504 (`!escaped && !opaque`, extent inside the object), 524.
4. 304-319 with 230-248 (`sas_writes`: only an exact INT32 STORE counts, any other overlap returns 0).
5. 325 and 251-263 (`sas_value_ok`).
6. 327-331 with 164-178 (`sas_may_def`).
7. NOTHING: the scan at 327-331 ends at `c->idx`; 335-340 looks at the slot only.
8. 335-340.
9. 213-225, 486, 490 (`c->call >= 0`), 192 and 325 (volatile).
10. 196, 198, 200-201, 205, 270-293 (`sas_call_has_vfp_arg`, used at 491).
11. 498-505 (reads of the object, also from a candidate left alone), 509-527, 524 (volatile stores kept).
12. 545-561 (shift of the PARAM indices), 581-584, 574 (`gsym_cse_insert_before`; a label table through `&&L` followed the insertion in `out/d1.c`).
13. 493-494.

**Tried.**
- 1: `out/b1.c` (`&&L` loop that rewrites the slot and `goto *t` to the label at the PARAM): HIT, wrong at -O1/-O2/-Os, right with the pass off: sas-ijmp-label-not-an-entry.md.
- 7: `out/sas_param_redef.c` (`use(1, s, x++)` with `s = {x, y}`) and `out/e3.c`: HIT, right with the pass off: sas-value-redefined-before-call.md.
- Also found, in another function: `out/e2.c` (an address-taken parameter loaded twice over `*q = 99`): HIT through ssa:cprop, not this pass: cprop-load-redundant-over-store-through-param-address.md.

**Open.**
- Attacked and not wrong, so "attacked, not guarded" at best: stores split by `switch` table entries (`out/b3.c`, the stores did not qualify, so it proves little); a vreg redefined by `x += 3` between store and PARAM (`out/c4.c`; `out/g6.c` was rejected as invalid C); two words of one `P` vreg; narrow values (`out/e1.c`, `out/j1.c`: shorts, chars, signed/unsigned casts); 64-bit halves (`out/c2.c`); struct passed twice, in two calls, as argument of a nested call (`out/c1.c`, `out/f1.c`); variadic callee with struct, int and struct after (`out/i1.c`); stack words and tail-call shapes (`out/h1.c`, `out/a2.c`); loops, unrolled loops, always_inline copies of the call (`out/f5.c`, `out/k1.c`); array elements as arguments (`out/j6.c`); sibling-scope slots (`out/j5.c`); a label table `static void *tab[] = {&&L1, &&L2}` after a rewritten call (`out/d1.c`, labels followed).
- Not attacked: HFA/_Complex detection edge cases (union of floats is not an HFA for tcc and not tested against another compiler: judged against tcc -O0 only); `argc + words - 1 > 0x7FFF` (494), `tcc_ice` at 575 and `tcc_ir_pool_ensure` at 565 never ran; duplicated call ids after unrolling or inlining (the shift loop at 549-560 counts `argc` PARAMs backwards and would take another copy's PARAMs if one of this call's were missing; no program found that); a PARAM whose CALL lies in another branch than the next call with the same id (cross-jumping runs later); a store through an op with a frame operand beyond `sas_nops` (UMAAL is skipped at line 101: its fourth operand is ignored, a frame operand there cannot be produced from C); unaligned/packed struct words (rejected as not exact in the programs tried by reading, not run).
- Judged programs about 31 of the 40 allowed; "missed" never came back for programs that carried the pragma, except the ones with the pass off. Under soft float the pass cannot be reached in the programs tried (SRA first), so the judge's own coverage run (soft) can report "missed" for programs without the pragma.
- The whole function (lines 454-596) and its helpers were reviewed.

## `sas_nops`

- hash: b66f9988e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of pool operands of an op: dest+src1+src2, plus the slot-3 operand unless the op is UMAAL.

**Needs.**  none beyond the types

**Checked by.**  1. op_props/irop_config tables; same expression as sra.c:792, slot_const_store_fold.c:71, param_copy_alias.c:49.
2. UMAAL is created by regalloc_entry.c after every pass ("unseen by every pass before"), so this pass never sees it.

**Tried.**  none beyond the types

**Open.**  nothing

## `sas_frame_ref`

- hash: 450c6c4fd9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a direct operand as a frame access (1, with offset and width), the frame address (2), an access of unknown extent (3), or not a frame reference (0).

**Needs.**  
1. only operands naming the function's own frame (not params, not vreg-based) return nonzero
2. non-lval means the address escapes (2)
3. width equals the bytes actually accessed (struct size, llocal 4, complex, scalar)
4. an unknown width gives 3, never a guess

**Checked by.**  1. line 112 (STACKOFF, vreg<0, !is_param, irop_is_local).
2. line 115-116.
3. lines 117-141; struct size from type_size, scalar from ir_opt_store_btype_size_bytes.
4. lines 127-128, 138-139.

**Tried.**  a3 (struct of 8/16 bytes, int stores, loop, switch, float arg) ran 18 of 24 lines (not 119-120, 128, 134-135, 139: llocal, unknown width, complex); same. a1, a2 and v1.c did not run it (verdicts)..

**Open.**  The complex width (line 134) and the sz<=0 paths were not run. A type_size of a flexible/zero-size struct returns 3 (opaque), which is safe.

## `sas_obj_at`

- hash: 5a743e010b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the SasObj for the frame object containing off, creating it on first use, or NULL when off is in no object.

**Needs.**  
1. one SasObj per frame object (keyed by lo)
2. growth keeps earlier pointers valid for the caller's use

**Checked by.**  1. line 150 compares lo, lo comes from tcc_ir_frame_object_at.
2. NOTHING in this function: a pointer returned earlier dangles after a later realloc; callers (sas_scan line 412, tcc_ir_opt_struct_arg_split lines 488-489) use `ob` only before the next sas_obj_at call, and c->obj is stored as an index.

**Tried.**  Read the callers: sas_scan uses `ob` immediately; the rewrite loop converts the pointer to an index at once. No dangling use found. a3 ran it.

**Open.**  Operand whose offset lies in no object returns NULL and is then ignored by sas_scan (line 413): an access starting outside every object is not recorded. Not constructed.

## `sas_may_def`

- hash: f2276aa5aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Could instruction q give vreg v a new value: a non-lval dest equal to v, or any operand equal to v in an op with an updated source, a slot-3 operand or an accumulator.

**Needs.**  
1. every instruction that redefines v between the stored value and the call is reported
2. operands are walked with the right count (see sas_nops)
3. an lval dest holding v is a store through v, not a def

**Checked by.**  1. lines 177-178 (dest non-lval, or the exotic ops: any operand mention).
2. sas_nops.
3. line 177 `!o.is_lval`.

**Tried.**  a1 t2, a2 t1-t4 (v modified by a call through &v, by the argument expressions, by conditional assignments) compare equal at all levels; the pass did not reach sas_may_def in the judge, so these are not evidence. Why no judge program reaches it (verification, claude-opus-5-5): the sra pass (regalloc_entry.c:2904, no -fno- option) already splits every by-value struct argument a short program builds; the structs it leaves have an Addr[StackLoc] use (sub-word or indexed stores, `s.a += i`), which sas_scan marks escaped, so c->ok fails before sas_call_has_vfp_arg/sas_resolve. With TCC_DISABLE_PASS=sra (IR dump of a 2-field struct passed twice: ra:struct_arg_split rewrites it), a1, a2, a3 and v1.c (two-word and three-word structs, stored vreg advanced after the store, call through &v) print the gcc -O2 output at -O1, -O2 and -Os on QEMU (tcc_run, no line counts). (rework, Opus 2026-12-10) The pass is reached under `// float-abi: hard` with compound-literal arguments: c2.c (usef(float, S, int) and used(T, double, int) / usei(int, T, int) with `(S){x, y}`, `(T){x, y, 2}`) and c3.c (c1.c under hard float: 8/12/16-byte literals with arguments after them, a {"hello", 5} string-pointer word, a literal in a loop): `same`, 12 of 13 lines ran (c3), every stored vreg scanned to the call; line 178 (a redefinition found) not hit: a program that redefines a literal's word between it and the call reads and writes one variable in two arguments (unsequenced, UB). The same c1.c under soft float never gets a candidate (`same`, only sas_is_cand_param 7 of 26, return at line 188: the PARAM is no struct operand there).

**Open.**  The reject path (line 178: a stored vreg redefined before the CALL) not run by a judged program; with TCC_DISABLE_PASS=sra a1/a2 covered it on QEMU (verifier, no line counts).

## `sas_is_cand_param`

- hash: 5add23cec8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether a FUNCPARAMVAL is a by-value struct of 4, 8, 12 or 16 bytes read from a plain, non-volatile, non-HFA frame object with alignment at most 4, and gives its offset, size and word count.

**Needs.**  
1. the PARAM's operand is a whole direct frame struct, not llocal/complex/volatile
2. width equals the struct size
3. size is 1..4 words
4. the AAPCS alignment is <= 4 so splitting in words keeps register placement
5. not an HFA (VFP register path)

**Checked by.**  1. lines 191-194.
2. line 199.
3. line 197.
4. lines 201-203; same min(aapcs, align) as arm-thumb-callsite.c:244-247, so the callsite agrees.
5. lines 204-207 (gfunc_hfa).

**Tried.**  a3 ran 21 of 26 lines with Q (16 bytes) and S (8 bytes) structs; a float-first call; same. The aligned/packed struct case was not run.

**Open.**  Struct with __attribute__((aligned(8))) or packed: the callsite uses the same min(), so the pass and the ABI agree by construction. Not run.

## `sas_call_of`

- hash: e0e991b2b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the next FUNCCALLVAL/FUNCCALLVOID with the PARAM's call id, or -1.

**Needs.**  
1. the first following call with that id is the call that consumes the PARAM (ids unique per live call sequence)

**Checked by.**  1. NOTHING beyond the id match: a clone of a PARAM/CALL sequence with a reused id still gives the textually next call, which is the right one.

**Tried.**  a3 (several calls, calls in loops, nested use); same.

**Open.**  If two live sequences with the same cid interleave (a duplicating pass that keeps ids), the pairing is wrong; no such pass found, not run.

## `sas_writes`

- hash: bb2f18b4fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Does instruction q write any of frame bytes [lo,hi); sets *exact_word for a 32-bit INT32 STORE of exactly that word.

**Needs.**  
1. every instruction that can write those bytes returns 1
2. exact only for a full, plain word store (not llocal, complex, volatile-irrelevant)
3. unknown extent counts as a write
4. writes through pointers, calls and memory ops that name the object are excluded by the caller via ob->escaped/opaque

**Checked by.**  1. lines 235-245: only the dest operand is looked at; stores through a pointer, calls and the like are covered by sas_scan (r==2 -> escaped, line 416-418; non-STORE dest -> opaque, line 419-420), not here.
2. lines 246-248.
3. lines 242-243.
4. struct_arg_split.c: sas_scan.

**Tried.**  a3 did not run it in the judge (no sas_resolve call reached). IJUMP-entry hole is the open report. Why no judge program reaches it (verification, claude-opus-5-5): the sra pass (regalloc_entry.c:2904, no -fno- option) already splits every by-value struct argument a short program builds; the structs it leaves have an Addr[StackLoc] use (sub-word or indexed stores, `s.a += i`), which sas_scan marks escaped, so c->ok fails before sas_call_has_vfp_arg/sas_resolve. With TCC_DISABLE_PASS=sra (IR dump of a 2-field struct passed twice: ra:struct_arg_split rewrites it), a1, a2, a3 and v1.c (two-word and three-word structs, stored vreg advanced after the store, call through &v) print the gcc -O2 output at -O1, -O2 and -Os on QEMU (tcc_run, no line counts). (rework, Opus 2026-12-10) The pass is reached under `// float-abi: hard` with compound-literal arguments: c2.c (usef(float, S, int) and used(T, double, int) / usei(int, T, int) with `(S){x, y}`, `(T){x, y, 2}`) and c3.c (c1.c under hard float: 8/12/16-byte literals with arguments after them, a {"hello", 5} string-pointer word, a literal in a loop): `same`, 16 of 17 lines ran (c3), not 243 (an access of unknown extent). The same c1.c under soft float never gets a candidate (`same`, only sas_is_cand_param 7 of 26, return at line 188: the PARAM is no struct operand there).

**Open.**  sas_resolve relies on sas_scan's escaped/opaque flags for writes sas_writes cannot see; the known gap is sas-ijmp-label-not-an-entry.md.

## `sas_value_ok`

- hash: 70330a7aec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Accepts a stored word as a replacement argument if it is a non-lval 32-bit constant, symbol address or a real vreg.

**Needs.**  
1. the word is a pure value (not a memory read, not llocal, not complex)
2. 32-bit integer
3. a symbol operand is accepted only as a plain SYMREF address
4. a vreg must be >= 0

**Checked by.**  1. line 254.
2. line 254.
3. lines 257-260.
4. line 263.

**Tried.**  Read only; the judge did not reach it. A vreg that is later redefined is checked by sas_resolve:333-335, not here. Why no judge program reaches it (verification, claude-opus-5-5): the sra pass (regalloc_entry.c:2904, no -fno- option) already splits every by-value struct argument a short program builds; the structs it leaves have an Addr[StackLoc] use (sub-word or indexed stores, `s.a += i`), which sas_scan marks escaped, so c->ok fails before sas_call_has_vfp_arg/sas_resolve. With TCC_DISABLE_PASS=sra (IR dump of a 2-field struct passed twice: ra:struct_arg_split rewrites it), a1, a2, a3 and v1.c (two-word and three-word structs, stored vreg advanced after the store, call through &v) print the gcc -O2 output at -O1, -O2 and -Os on QEMU (tcc_run, no line counts). (rework, Opus 2026-12-10) The pass is reached under `// float-abi: hard` with compound-literal arguments: c2.c (usef(float, S, int) and used(T, double, int) / usei(int, T, int) with `(S){x, y}`, `(T){x, y, 2}`) and c3.c (c1.c under hard float: 8/12/16-byte literals with arguments after them, a {"hello", 5} string-pointer word, a literal in a loop): `same`, 8 of 10 lines ran (c3: the string literal's SYMREF word took line 258), not 255 (an lval/complex/non-int value) or 260. The same c1.c under soft float never gets a candidate (`same`, only sas_is_cand_param 7 of 26, return at line 188: the PARAM is no struct operand there).

**Open.**  IMM32 with a vreg field set is accepted by tag alone (line 261-262); harmless for a constant.

## `sas_call_has_vfp_arg`

- hash: ef910323c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Under hard float, true if any PARAM of the call is a float, double, complex or HFA struct (or its ctype is unknown).

**Needs.**  
1. every argument that would take VFP registers or force the stack is seen
2. soft float returns 0 since the stack/register rule is the same

**Checked by.**  1. lines 284-291 (FLOAT32/64, complex, struct HFA or no ctype).
2. line 274.

**Tried.**  a3 t3 has a float first argument and two struct arguments; it was judged same. The judge's run did not reach this function (coverage), so it is thin. Why no judge program reaches it (verification, claude-opus-5-5): the sra pass (regalloc_entry.c:2904, no -fno- option) already splits every by-value struct argument a short program builds; the structs it leaves have an Addr[StackLoc] use (sub-word or indexed stores, `s.a += i`), which sas_scan marks escaped, so c->ok fails before sas_call_has_vfp_arg/sas_resolve. With TCC_DISABLE_PASS=sra (IR dump of a 2-field struct passed twice: ra:struct_arg_split rewrites it), a1, a2, a3 and v1.c (two-word and three-word structs, stored vreg advanced after the store, call through &v) print the gcc -O2 output at -O1, -O2 and -Os on QEMU (tcc_run, no line counts). (rework, Opus 2026-12-10) The pass is reached under `// float-abi: hard` with compound-literal arguments: c2.c (usef(float, S, int) and used(T, double, int) / usei(int, T, int) with `(S){x, y}`, `(T){x, y, 2}`) and c3.c (c1.c under hard float: 8/12/16-byte literals with arguments after them, a {"hello", 5} string-pointer word, a literal in a loop): `same`, 17 of 19 lines ran (c2: the float and double arguments return 1 at line 285, and those calls stay unsplit with the right output), not 275 (soft float: no caller reaches it there) or 291 (an HFA argument). The same c1.c under soft float never gets a candidate (`same`, only sas_is_cand_param 7 of 26, return at line 188: the PARAM is no struct operand there).

**Open.**  Scans only PARAMs with the same call id before the call (line 280); a 64-bit integer argument is not treated as special, which is fine because scalars and words occupy the same slots with equal alignment.

## `sas_resolve`

- hash: bdea6b90b1
- status: draft
- report: sas-ijmp-label-not-an-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Finds for each word of the candidate the last exact 32-bit STORE feeding it, checks the stored value is stable up to the call, and that nothing rewrites the struct before the call.

**Needs.**  
1. the word's last writer is found on the straight line above the PARAM, with no branch, return or entry between
2. no non-exact write to the word in between
3. the stored value is pure and not volatile
4. a stored vreg is unchanged from the store to the CALL
5. nothing writes the struct between the PARAM and the call
6. control entering by other than fall-through is accounted for

**Checked by.**  1. lines 308-309, 318 (branch/return/no-fall-through, and target[j]).
2. lines 313-314.
3. line 326.
4. lines 331-335.
5. lines 339-344.
6. s->target from sas_scan (jump, jump table, is_jump_target); an IJUMP label is NOT covered - open report sas-ijmp-label-not-an-entry.md.

**Tried.**  a1 (3 words, rewrite after calls, loop), a2 (value changed by call through &v, conditional assignments), a3 (join of two arms, loop, switch) judged same; sas_resolve itself was not reached by the judge's coverage in these programs. Why no judge program reaches it (verification, claude-opus-5-5): the sra pass (regalloc_entry.c:2904, no -fno- option) already splits every by-value struct argument a short program builds; the structs it leaves have an Addr[StackLoc] use (sub-word or indexed stores, `s.a += i`), which sas_scan marks escaped, so c->ok fails before sas_call_has_vfp_arg/sas_resolve. With TCC_DISABLE_PASS=sra (IR dump of a 2-field struct passed twice: ra:struct_arg_split rewrites it), a1, a2, a3 and v1.c (two-word and three-word structs, stored vreg advanced after the store, call through &v) print the gcc -O2 output at -O1, -O2 and -Os on QEMU (tcc_run, no line counts). (rework, Opus 2026-12-10) The pass is reached under `// float-abi: hard` with compound-literal arguments: c2.c (usef(float, S, int) and used(T, double, int) / usei(int, T, int) with `(S){x, y}`, `(T){x, y, 2}`) and c3.c (c1.c under hard float: 8/12/16-byte literals with arguments after them, a {"hello", 5} string-pointer word, a literal in a loop): `same`, 26 of 32 lines ran (c2, c3: every word resolved and rewritten); the reject returns 314, 322, 327, 335, 343 and the jump-target stop 319 were not hit. The same c1.c under soft float never gets a candidate (`same`, only sas_is_cand_param 7 of 26, return at line 188: the PARAM is no struct operand there).

**Open.**  Known: sas-ijmp-label-not-an-entry.md. The scan from idx up checks target[j] only after writes at j, so a store that is itself a join point is accepted; it runs on every path, so that is correct. Targets strictly between PARAM and call are not checked (loops/diamonds there are covered because the scans are textual).

## `sas_add_cand`

- hash: 2a7f5a9f34
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a SasCand with the PARAM index, offset, size and word count, and call/obj unset (-1).

**Needs.**  none beyond the types

**Checked by.**  1. lines 437-441.
2. line 443 memset and 448-449.

**Tried.**  none beyond the types

**Open.**  nothing

## `sas_set_param_idx`

- hash: 7fa2b0e3c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Overwrites the call-id/param-index immediate of a PARAM with the same call id and a new index.

**Needs.**  
1. the PARAM has a src2 operand slot (every PARAM does)
2. the new index is within the encoding's range
3. the call's argc is updated to match

**Checked by.**  1. tcc_ir_op_set_src2 returns silently if !has_src2 (tccir_operand.c:1690).
2. the caller checks argc+words-1 <= 0x7FFF (struct_arg_split.c:497).
3. the caller calls ir_opt_change_call_argc (line 573).

**Tried.**  a1 t1 (calls with 3 arguments around a split struct) was judged same, but sas_set_param_idx did not run in it (verdicts: a1 runs only sas_is_cand_param); the renumbering seen in the dump is the sra pass's, not this one's (verification, claude-opus-5-5). Why no judge program reaches it (verification, claude-opus-5-5): the sra pass (regalloc_entry.c:2904, no -fno- option) already splits every by-value struct argument a short program builds; the structs it leaves have an Addr[StackLoc] use (sub-word or indexed stores, `s.a += i`), which sas_scan marks escaped, so c->ok fails before sas_call_has_vfp_arg/sas_resolve. With TCC_DISABLE_PASS=sra (IR dump of a 2-field struct passed twice: ra:struct_arg_split rewrites it), a1, a2, a3 and v1.c (two-word and three-word structs, stored vreg advanced after the store, call through &v) print the gcc -O2 output at -O1, -O2 and -Os on QEMU (tcc_run, no line counts). (rework, Opus 2026-12-10) The pass is reached under `// float-abi: hard` with compound-literal arguments: c2.c (usef(float, S, int) and used(T, double, int) / usei(int, T, int) with `(S){x, y}`, `(T){x, y, 2}`) and c3.c (c1.c under hard float: 8/12/16-byte literals with arguments after them, a {"hello", 5} string-pointer word, a literal in a loop): `same`, 3 of 3 lines ran (c2 usei(1, T, 6), c3 uset(T, z, w) / useq(x, y, Q, z): the arguments after the split struct renumbered by its extra words), output right at every level. The same c1.c under soft float never gets a candidate (`same`, only sas_is_cand_param 7 of 26, return at line 188: the PARAM is no struct operand there).

**Open.**  nothing

