# source/opt/flat/fusion/stackoff_addr_cse.c

## `tcc_ir_opt_stackoff_indexed_base_cse`

- hash: 1b461b9842
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns the number of bases it rewrote: every `LOAD_INDEXED`/`STORE_INDEXED` whose base is a raw `Addr[StackLoc[off]]` gets that base replaced by a TEMP holding the same address -- an existing prologue TEMP when one already holds it, otherwise a fresh TEMP assigned at function entry.

**Needs.**
1. The rewritten base names one concrete frame address: tag STACKOFF, not an lvalue, no vreg behind it, and an offset that is the object's offset.
2. One slot is one address: two bases with equal keys must hold equal addresses.
3. The address is the same at every rewritten use as where the TEMP is defined: the frame does not move in between.
4. A fresh TEMP's ASSIGN at index 0 dominates every rewritten use.
5. A reused prologue TEMP still holds the address at every rewritten use: no other definition anywhere in the function, and no use ahead of the definition.
6. The single-definition scan counts every form of definition a vreg can have.
7. The rewritten base keeps everything the lowering and the later passes read off it: btype, is_unsigned, the four aux bits.
8. The inserted ASSIGN leaves jump targets, switch targets, labels and frame-scope ends consistent.
9. The returned count tells the caller whether the IR changed.
10. The pass runs after every pass that reasons about a direct frame reference.
11. A base whose slot got no TEMP stays as it was.
12. Only the base slot of the instruction changes: src1 of a LOAD_INDEXED, dest of a STORE_INDEXED.

**Checked by.**
1. 283 and 336 test the tag and is_lval. NOTHING tests `irop_get_vreg(base) < 0` or `!base.is_param`, and 285 reads `base.u.imm32` where `irop_get_stack_offset` is the encoding-safe accessor: a vreg-backed STACKOFF operand's offset is the frontend's watermark, not a slot (regalloc.c:872), and a struct-btyped one keeps its offset in `u.s.aux_data`.
2. 285-288 and 338-340 key on the offset alone. For a concrete frame operand that is the address, and captures live in a range no local uses (tccir.h:817-820), so a capture cannot collide with a local.
3. NOTHING in the function. It holds because the ASSIGN goes to index 0 (375) and codegen addresses the frame FP-relative once SP can move (tcc.h:2963).
4. 375 inserts at index 0 and 371-372 keeps the address in the TEMP; index 0 is the only entry into a function, so a branch-free prefix cannot be entered past it.
5. 264-274 keeps the search inside a branch-free prefix, 207-229 demands one definition in the whole function, 349-350 leaves a use ahead of the definition raw.
6. 211-224. The op test at 217-219 is wrong for a STORE whose dest is a non-lval vreg: that STORE defines the vreg (`fp_defines`, opt/analysis/frame_ptr.c:49-52). Known bug stackoff-indexed-base-cse-counts-no-store-def; k1.c hits it. 220 skips every lval dest, including the STACKOFF-lval form `irop_dest_defines_vreg` counts (tccir_operand.h:616-617); that form carries a VAR vreg and the temp must be a TEMP, so I found no way to reach it.
7. 351-355.
8. `insert_instr_at` (opt/flat/loop/loop_ir_mutate.c:23-79) patches JUMP/JUMPIF and the switch tables and calls `tcc_ir_frame_scope_insert` (ir/frame.c:395), which moves label positions too; labels resolve through orig_index anchors (ir/frame.c:339) and the new instruction gets a fresh orig_index.
9. 375-379 -- but `insert_instr_at` returns `pos`, not 0, so only the insert at pos 0 is counted and pos stays at 1. No wrong code follows: pass 3 has already counted two rewrites for every fresh slot, so the caller still sees changes > 0 and rebuilds the CFG.
10. The caller: source/ir/regalloc_entry.c:3314-3315, `park` = -O2/-Os, beside global_addr_hoist and after phi resolution. frame_colour runs later (regalloc_entry.c:3602) but reads the rewritten bases through the vreg taint (ir/frame.c:2482-2503, 2588-2593), so the object stays live and keeps its bytes.
11. 291-292 (slot table full) and 341-342 (no TEMP for the slot).
12. 282 and 335 pick the slot, 356-359 write it back.

**Tried.**
- Need 1 and 2, a base with a vreg behind it or btype STRUCT: no program reached one. A register-passed struct param (q1.c, q2.c) and a stack-passed one (p2.c) never leave a raw STACKOFF base, so the pass does not fire on them. Nothing tested.
- Need 3: b1_vla.c (a VLA in the same frame, accesses after VLA_ALLOC) and b1_alloca.c (`__builtin_alloca`): same.
- Need 4: c2_goto.c and c3_goto.c, a computed goto back into the prologue region with the reuse path firing: same. A `&&`label` leaves no is_jump_target, so the prologue scan runs past it, but a branch-free prefix still runs before any jump can be reached.
- Need 5: c3_goto.c, k1.c and t1.c exercise the reuse path (two TEMPs in t1.c); the guard at 349-350 never fired, because every prologue TEMP I could build sits at index 0.
- Need 6: k1.c is the known bug; no other missed definition form found.
- Need 7: b1_vol.c (volatile array), p4.c (signed and unsigned char and short), p5.c (long long, LDRD/STRD pairs), n4.c (constant indices): same.
- Need 8 and 11: p1.c (35 distinct offsets, so 292 runs and the last three stay raw), n2.c (if-converted diamond), s3.c: same.
- General: v1.c, v3.c, b1_two.c, s2.c (fresh TEMP, one to three slots), n4.c: same. 15 programs judged; the one hit is the known bug.

**Open.**
- A nested function's captured variable as the base (chain-relative, machine_op.c:169-177): n1.c is rejected by clang, so it is unjudged. The ASSIGN at index 0 would read R10 at entry, which looks right, but it is unverified.
- Lines 238, 318 and 321 never ran (fewer than two instructions, a single use, vreg exhaustion).
- The `== 0` at 375 is a real defect in the count; I found no program in which it changes code.

## `tcc_ir_opt_stackoff_addr_cse`

- hash: f9fb3ef255
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For every frame-slot address `Addr[StackLoc[X]]` that is the literal operand of two or more ADDs whose other operand is a vreg (at most 32 distinct X), it inserts one `T <- Addr[StackLoc[X]]` ASSIGN before instruction 0 and replaces each such literal by the new TEMP. It runs once, in `run_opt_pipeline` (function_pipeline.c:103), before the SSA passes and the later memory passes.

**Needs.**
1. Two operands with the same `u.imm32` name the same address: both are plain frame-slot addresses of the same kind. That means tag STACKOFF, vreg_type 0 (not the `&Vn`/`&Pn` spill encoding), the same is_param, and a non-struct encoding, because struct operands split `imm32` into ctype and 16-bit offset.
2. The address is constant for the whole function, so one evaluation at entry equals every evaluation at a use. It must hold with VLA/alloca, calls with stack arguments, and frame relayout.
3. The ASSIGN runs before every use on every path: it is the first instruction, and entries into the old first instruction (loop back edges, `goto *p`, `asm goto` labels) only come after the entry has run it.
4. The insertion at index 0 moves every index-valued thing: JUMP/JUMPIF targets, switch tables, frame scopes, label positions, `is_jump_target` flags.
5. Each replacement has the right type: the new vreg's btype and signedness agree with the operand it replaces. Nothing is lost that the literal carried, for example `aux` marks.
6. The TEMP is fresh and defined once, and analyses cached before the pass are not read after it.
7. Only the ADD source operand is rewritten, never a destination or an lval. The other operand really is a vreg.
8. The later passes (frame lifetimes and colouring, store/load forwarding, dead-store passes, SSA) treat a long-lived pointer TEMP defined at entry as the address of slot X. Every pointer derived from it reaches the slot, including from before the first store.
9. Offsets beyond the 32-slot table stay untouched and correct.

**Checked by.**
1. Lines 73 and 75 test only the tag and `!is_lval`. vreg_type == 0, is_param and the struct encoding: NOTHING. The key is `u.imm32` alone (81, 84, 144, 147). An ADD with an `&Vn`/`&Pn` literal never reached the pass in the programs and corpus I looked at (see Tried).
2. NOTHING in this function (the comment on lines 42-44 is a claim). The callee side: arm-thumb-frame.c reserves the outgoing area in the prologue, so sp does not move around calls.
3. Line 120 (`gsym_cse_insert_before(ir, 0, ...)`): the ASSIGN becomes instruction 0. ir_insert.c:30-39 sends jumps to the old instruction 0 to index 1, past the ASSIGN, which is right because the entry already ran it. frame.c: label_resolve finds labels by `orig_index`. The new quad has orig_index 0, so a label at the function start resolves to the ASSIGN, which is harmless.
4. ir_insert.c:gsym_cse_insert_before, lines 30-55: jumps, switch tables, `tcc_ir_frame_scope_insert` (scope ends, label positions, scope starts).
5. Lines 111, 113 and 150-151: btype comes from the sample on the ASSIGN and from each use on the replacement; `is_unsigned` is copied. `aux` is not copied and nothing tests it. This only matters for lval operands, and a non-lval address carries no access marks.
6. Lines 106-107 (fresh TEMP, failure skips the slot), 117-123 (one ASSIGN per slot). function_pipeline.c:105-114 invalidates `pipeline_ctx` before its next reader, `gens_bool_ex`; lea_fold and lea_rmw_fold build their own data.
7. Lines 69-80, 140-143: src1/src2 only, `op.is_lval` and `irop_has_vreg(other)` are tested, and the loops at 62 and 129 look only at ADD.
8. NOTHING in this function. Downstream passes are not reviewed here.
9. Lines 87-88 and 148-149.

**Tried.**
- 2: VLA in a loop and `__builtin_alloca` next to hoisted `&a[i]` uses (out/c1.c, c2.c): same. v1.c, with 36 arrays, so the 32-slot cap and register pressure were hit (line 88 ran): same.
- 1: struct passed by value on the stack next to a local array (c3.c), an address-taken parameter (c4.c), `&x`/`&y` of scalars (d1.c, dump only). All only give `T <- &Pn` ASSIGNs, never a literal in an ADD. A scan of the IR of 400 tests/ir_tests programs before and after the pass found no `&V/&P/&T` operand in an ADD/SUB. Char, short, long long, double and struct element arrays (q1.c, q2.c, q3.c): same. 64-bit adds with a cast address (e1.c, e2.c): the IR uses an ASSIGN of the address, never a literal.
- 3 and 4: loop header at instruction 0 (r4.c), `&&label` at instruction 0 with `goto *p` (r5.c), computed goto in the body (r2.c), setjmp/longjmp (r3.c), `asm goto` (x1.c), a loop with a counter that changes the indices (b2.c, q4.c): all same.
- 5: signed and unsigned pointer compares with negative index parts (u1.c): same. Narrow element types as above.
- 8: store, call that reads or writes through `&a[i]`, then direct reads or writes of other elements (h1-h4.c, t1.c), memcpy into `&a[i]` (g4.c), pointer stored in a global (g3.c), a base with negative index parts (p1-p3.c, no hoist happened there), 64-bit and stack parameters with two hoisted arrays (w1.c): same. g1.c and g3.c are hits; they are the known bug known-bits-call-ignores-indexed-stack-address.md (the IR interpreter names known_bits, which runs before this pass). They use constant-stored arrays; with run-time values (h1.c, h3.c) the result is the same.
- 6: not tried beyond reading the code.

**Open.**
- Weak on 1 and 8: there is no way to switch this pass off (no `tcc_ir_opt_pass_disabled` test in it, gdb has no line info for it). I could not compare "with and without the hoist" for the same program, only the IR before and after. So the cases that stayed "same" prove little about the downstream passes, which see a TEMP defined at index 0 instead of a literal.
- Condition 1 (vreg-backed or is_param/struct STACKOFF operand in an ADD) is unguarded and I could not build a program that reaches it. If an earlier pass can fold `&Vn` into an ADD, two address-taken variables with equal spill-offset metadata would be merged.
- Condition 8: dead_local_slot, frame_colour/frame_lifetimes and the memory passes were not read, only run on small programs. Those known bugs (stack-addr-cse-ignores-control-flow.md, dls-vreg-slot-offset-below-seed.md) are in other functions.
- Not looked at: ARM codegen of `ASSIGN T <- Addr[StackLoc]` when the offset exceeds 4095, and register allocation of a TEMP live over the whole function with many calls beyond v1.c and w1.c.
- 39 of the 40 generated programs are used. No new bug and no NAME.md.

## `sac_mark_ptr`

- hash: 0abebd5ac5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Marks `vr` as 64-bit via `tcc_ir_vreg_type_set_64bit` when `PTR_SIZE == 8` and `vr >= 0` (a no-op on 32-bit ARM).

**Needs.**  none beyond the types

**Checked by.**  `stackoff_addr_cse.c:23-27` (trivial LP64 pointer-width setter).

**Tried.**  none (trivial; compile-time no-op on ARM `PTR_SIZE == 4`).

**Open.**  none

## `sib_find_prologue_addr_temp`

- hash: 085b4c0eb2
- status: draft
- report: stackoff-indexed-base-cse-counts-no-store-def.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans `[0, prologue_end)` for an `ASSIGN` loading raw `Addr[StackLoc[off]]` into a `TEMP` `vr` with `defs == 1` across the function, returning `vr` and setting `*def_idx`.

**Needs.**
1. `q` in `[0, prologue_end)` is `TCCIR_OP_ASSIGN` with `src1` a non-lval, non-llocal `IROP_TAG_STACKOFF` matching `off` (non-`STRUCT` split encoding), and `dest` a non-lval `TEMP` vreg.
2. `vr` has exactly one defining instruction in the entire function (`[0, n)`), counting `STORE`s whose dest defines `vr` (`irop_dest_defines_vreg`) while skipping memory stores through `vr`.
3. `prologue_end` covers straight-line entry code dominating all uses after `*def_idx`.

**Checked by.**
1. `stackoff_addr_cse.c:194-206`.
2. `stackoff_addr_cse.c:207-225`. **NOTHING** counts `TCCIR_OP_STORE` when `irop_dest_defines_vreg(dest)` is true (`stackoff_addr_cse.c:217-219` skips all `STORE` ops unconditionally — open report `stackoff-indexed-base-cse-counts-no-store-def.md`).
3. `stackoff_addr_cse.c:264-274` (`tcc_ir_opt_stackoff_indexed_base_cse` stops `prologue_end` at branches and jump targets, and line 349 skips uses at `i < existing_def`).

**Tried.**  `out/sib_and_pack64_cov.c`, `out/sib_store_interm.c`, `out/s64_and_sib_extra.c` (`same`, up to 26/30 lines ran, covering reuse, multiple arrays, `dest_is_lval`, and mismatching offsets). Did not duplicate open report `stackoff-indexed-base-cse-counts-no-store-def.md`.

**Open.**  none
