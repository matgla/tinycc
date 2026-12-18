# source/opt/flat/memory/struct_arg_split.c

## `tcc_ir_opt_struct_arg_split`

- hash: 0e0614a9e5
- status: draft
- report: sas-ijmp-label-not-an-entry.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Replaces eligible by-value struct `FUNCPARAMVAL` arguments with per-word 32-bit scalar `FUNCPARAMVAL`s fed by their resolving `STORE` values, removes all non-volatile `STORE`s to objects with no remaining readers, and shifts later argument indices and `call` `argc`.

**Needs.**
1. Target follows AAPCS word-splitting (not x86_64), frame not relaid, no static chain/nested funcs, `sas_scan` succeeds (`> 0`).
2. Each converted candidate `c` is in a non-escaped, non-opaque frame object whose every read is a converted candidate (`ob->reads == 0` after restoring `!c->ok` counts), `!s.target[i] && !s.target[i+1]`, `!sas_call_has_vfp_arg`, and `argc + words - 1 <= 0x7FFF`.
3. `sas_resolve` finds an exact non-volatile 32-bit `STORE` for every word in the same BB with no intervening branch/jump-target/overwrite, and `sas_may_def` catches EVERY instruction between `found` and `c->call` that can modify `vreg(v)` (including `STORE StackLoc[V_var]` where `dest.is_lval == 1`, and calls/pointer stores when `v` is an address-taken `VAR`).
4. Non-volatile `STORE`s of dead objects (`ob->stores_gone`) are NOPed before rewriting candidates, and volatile `STORE`s are kept.
5. Rewriting candidates in reverse index order updates `pidx`, `argc`, and `s.cand[m].call` (`m < k` with `call > p`) consistently.

**Checked by.**
1. Lines 460-478.
2. Lines 488-510 (`c->ok`, `reads++` for `!c->ok`, re-check `reads/escaped/opaque`); `sas_scan` misses `IJUMP` targets (`sas-ijmp-label-not-an-entry.md`).
3. `sas_resolve` (`struct_arg_split.c:298-346`) and `sas_may_def` (`struct_arg_split.c:165-181`) — NOTHING in `sas_may_def` recognizes `TCCIR_OP_STORE` to a `VAR` (`dest` is `IROP_TAG_STACKOFF` with `dest.is_lval == 1`, so `!o.is_lval` at line 177 is false), nor calls/pointer writes when `v` is an address-taken `VAR`.
4. Lines 513-532 (`!tcc_ir_access_is_volatile(ir, d)`).
5. Lines 535-591.

**Tried.**
- `out/t25_sas_natural_hit.c` (88/98 lines, `same`), `out/t18_sas_sra_off.c` (`same` with `TCC_DISABLE_PASS=sra`), `out/t28_sas_split_stack.c` (42/98 lines, `same`): exercised single/multi-arg splits, stack-splitting, store elimination, and `mut(&y)` / `y = 99` between store and call; in all cases the frontend/SSA loaded `VAR`s into `TEMP`s (`T0 <-- V0 [LOAD]; StackLoc[s] <-- T0 [STORE]`) rather than storing `V0` directly, so `T0` remained immutable up to `call`.

**Open.**
`sas-ijmp-label-not-an-entry.md` is already open. The missing `TCCIR_OP_STORE`-to-`VAR` and address-taken-`VAR` checks in `sas_may_def` (`struct_arg_split.c:177`) are latent if an earlier pass leaves a `VAR` directly in `STORE`'s `src1`.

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

## `sas_scan`

- hash: 796f2523dd
- status: draft
- report: sas-ijmp-label-not-an-entry.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Aborts (`-1`) on asm/nonlocal/chain/returns-twice ops, returns `0` if no candidate by-value struct `FUNCPARAMVAL` exists, else builds `s->target[]` and classifies every frame object's `escaped`, `opaque`, and non-candidate `reads` counts.

**Needs.**
1. No instruction may have hidden frame effects (`asm`, `nonlocal`, `chain`, `IROP_A_RETURNS_TWICE`) or call a `returns_twice` library function (e.g., `setjmp`).
2. `s->target[]` marks every instruction reachable other than by fall-through (`is_jump_target`, `JUMP`, `JUMPIF`, `SWITCH_TABLE`, and `IJUMP`/computed goto targets).
3. Every frame reference (`sas_frame_ref`) across all operands (`sas_nops`) of every non-NOP instruction is recorded against its frame object: non-lval address sets `escaped`, unknown/out-of-bounds/non-`STORE` write sets `opaque`, non-candidate read increments `reads`.
4. Only `FUNCPARAMVAL` struct operands matching `sas_is_cand_param` are excluded from `reads`.

**Checked by.**
1. Line 360 checks `IR_HZ_ASM | IR_HZ_NONLOCAL | IR_HZ_CHAIN` and `IROP_A_RETURNS_TWICE` — NOTHING calls `tcc_ir_calls_returns_twice(ir)` for library `setjmp` (`FUNCCALLVAL`).
2. Lines 372-393 (`is_jump_target`, `JUMP`, `JUMPIF`, `switch_tables`) — NOTHING handles `IJUMP` (`sas-ijmp-label-not-an-entry.md`).
3. Lines 396-431 (`sas_nops`, `sas_frame_ref`, `sas_obj_at`, `escaped`, `opaque`, `reads`).
4. Lines 404, 426 (`cand_param && k == has_dest`, and `tcc_ir_opt_struct_arg_split:502-504` restores `reads++` if `!c->ok`).

**Tried.**
- `out/t28_sas_split_stack.c` (53/60 lines), `out/t25_sas_natural_hit.c` (48/60 lines), `out/t29_sret_dealias_loop.c` (45/60 lines): `same` at all levels; covered switch tables, `escaped`, multi-word candidate scanning, and `reads` accounting.

**Open.**
`sas-ijmp-label-not-an-entry.md` is already open for `IJUMP`. Missing `tcc_ir_calls_returns_twice(ir)` at line 360 is latent; in `sas_resolve`, `JUMPIF`/`JUMP`/call barriers around `setjmp` make it hard to trigger a split across library `setjmp` without a post-`setjmp` `STORE` overwrite.
