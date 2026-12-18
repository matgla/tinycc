# source/opt/flat/scalar/const_call_fold.c

## `tcc_ir_detect_switch_func`

- hash: 72d463ed2a
- status: draft
- report: none
- by: Kimi-K2.8-Preview (low), 2026-12-04
- kind: rewrites

**Says.**  If the function's final IR is a one-parameter, 32-bit-scalar dispatcher built only of
NOP/ASSIGN/STORE(global)/ADD/SUB/CMP/JUMP/JUMPIF/RETURNVALUE, it snapshots the ops (with barrel-shift
annotations and global-store symrefs) into a `TCCFuncSwitchSnapshot` for caller-side constant folding;
returns 0 otherwise.

**Needs.**
1. One parameter only, 32-bit-or-smaller scalar, not address-taken.
2. Only the nine whitelisted ops appear; anything else (SELECT, OP_LOAD, SHL/SAR, calls, SWITCH_TABLE) rejects.
3. ASSIGN/ADD/SUB destinations are plain vregs (no lval, no llocal).
4. Every value operand is a plain vreg or an immediate of btype INT8/INT16/INT32 (no 64-bit, FP, complex, lval).
5. JUMP/JUMPIF targets lie inside [0, n).
6. At least one RETURNVALUE, all with the same btype, and that btype is INT8/16/32.
7. A barrel-shift annotation sits only on src2 of ADD/SUB/CMP and has type 1..4 (the sim applies it to src2 only).
8. Global loads cannot reach the snapshot: loads are TCCIR_OP_LOAD, rejected by (2); hence the flags-4
   "ASSIGN LOAD form" path is dead and its missing is_unsigned in the replay is moot.
9. STORE destinations are lval symrefs of btype INT8/16/32 (sym, addend, flags recorded).
10. The sim's 32-bit-wrapped ADD/SUB and untruncated ASSIGN values match the IR: narrowing in this IR
    happens only via explicit shift pairs or typed loads, both rejected by (2)/(4).

**Checked by.**
1. const_call_fold.c:339, :343-349 (`parameters_count != 1`, piv flags, `addrtaken`).
2. const_call_fold.c:371 switch with `default: goto fail` at :503.
3. const_call_fold.c:379-383 and :436-440.
4. const_call_fold.c:261-284 (`switch_func_decode_operand`), called at :393, :417, :444, :447, :460, :463, :492.
5. const_call_fold.c:473 and :482.
6. const_call_fold.c:496-499, :508-511.
7. const_call_fold.c:311-314 checks type 1..4; that the annotation is on src2 is only the fusion pass's
   invariant (barrel_shift.c fuses into src2, swapping commutative operands) — NOTHING in this function.
8. NOTHING in this function — follows from (2); confirmed by dump: every global/param load is TCCIR_OP_LOAD.
9. const_call_fold.c:411 and :289-295.
10. NOTHING — attacked, not guarded (see Tried).

**Tried.**
- ctl.c/fold_ctl.c/neg_cmp.c/ucmp.c: if-chains, signed/unsigned compares, negative values, `return x` tail — same.
- narrow_assign.c/narrow_add.c/uchar_param.c/uchar_par2.c/schar_cmp.c/sc_ret.c: narrow casts/params/returns —
  all rejected before snapshot (casts give SHL/SAR, narrow params give OP_LOAD, if-tails become SELECT); missed.
- bshift.c/bshift2.c/bshift3.c: shifts fused into SUB/CMP src2 (LSL/LSR/ASR), folds fire, results right — same.
- st_only.c/st_narrow.c/st_addend.c/st_vol.c/st_ret.c/glob_short.c/ld32.c/uchar_load*.c: global stores with
  replay (int, signed char, array addend, volatile, stored-then-computed return) fold correctly; any load
  rejects the function — same.
- loop_sim.c: while-loop dispatcher, snapshot taken, folds — same.
- uchar_load.c/ushort_load.c: aimed at the lost is_unsigned of a replayed symref load — unreachable, loads
  are OP_LOAD and rejected (missed).

**Open.**
- The flags-4 LOAD-form path (:386-390) looks dead: no program made an ASSIGN with an lval-symref src1.
  If some pass ever emits one, the replay rebuilds the symref without is_unsigned (emit_replay_op :955) —
  an unsigned narrow global would load sign-extended. Not reachable today, no program found.
- Early-reject lines 338, 344, 347-349, 353 never ran under the judge (no two-param or 64-bit-param probe).
- Caller side (`tcc_ir_opt_switch_call_replace`, replay emission, FUNCPARAMVAL NOP-ing) only reviewed as far
  as the attacks exercised it; it is a separate function.

## `tcc_ir_opt_const_call_replace`

- hash: 49f1732489
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces each FUNCCALLVAL to a function cached as constant-returning with `dest = #const` (NOP if no dest) and NOPs that call's FUNCPARAMs.

**Needs.**
1. src1 names the called function itself, not an object holding its address.
2. The cache entry is for this same function (not another one sharing the token).
3. The body that was analysed is the one that runs (not a replaceable weak definition).
4. The callee has no effect and returns the constant for every argument list.
5. The constant keeps the return value's width, signedness and float format, both halves for 64-bit.
6. A call with no destination vreg has no result stored anywhere else.
7. Only this call's FUNCPARAMs are removed, and all of them.
8. A removed FUNCPARAM has no effect of its own (e.g. its operand is not a volatile read).
9. The rewritten quad keeps the same destination and has a valid operand layout.

**Checked by.**
1. NOTHING in this function (157-159 test only for a sym; the front end loads a pointer into a temp first, seen in sl.ir).
2. 163 (func_cache_token, nested functions); `state.c` resets the count per TU.
3. `function.c`: body_is_final (line 1441), at definition time only; nothing at the use.
4. `const_call_fold.c: tcc_ir_detect_const_result` (only ASSIGN to a vreg and RETURNVALUE).
5. 180-186 with the cached btype.
6. 173.
7. 195-202 (call_id; relies on ids being unique in the function).
8. NOTHING. False: see Open.
9. 166, 179, 187-188.

**Tried.**
- 1: static local function pointer named like a cached function (sl.c): same, call is indirect.
- 2: `auto` forward-declared nested function shadowing a cached one (nfwd.c): hosts reject it; IR shows it is not folded. gnu_inline redefinition (gi.c): tcc rejects.
- 3: weak redeclaration after the definition, before or after the caller (w3.c, w4.c): call kept. `#pragma weak` after the definition (w1.c, w2.c): folded, but the symbol is also emitted strong.
- 4: volatile read in callee body (vol.c): call kept.
- 5: unsigned, narrow, _Bool, 64-bit, float, double, -0.0, denormal, complex, pointer returns, converted locals (types.c, cplx.c, ptr.c): same.
- 7: nested calls, struct argument, discarded results, loop and ?: (nest.c, disc.c): same.

**Open.**
- Condition 8 is false: `extern volatile int reg; static noinline int one(int a){return 1;} int arg(void){return one(reg);}` (out/vol2.c) reads `reg` at -O1 and not at -O2/-Os; the IR after this pass has a NOP where the PARAM was. Seen in disassembly only. The judge cannot observe a volatile read, so no bug report was filed. Likely fix (S): keep the read of a volatile lval operand when NOPing a FUNCPARAM, or do not fold that call.
- 3 with a second TU overriding the symbol was not run (the judge takes one file); why w3/w4 are not folded was not traced.
- Line 175 never ran under the judge.
- `#pragma weak` after a definition leaving the symbol strong looks like a front-end defect; not compared with gcc here.

## `tcc_ir_opt_switch_call_replace`

- hash: 7955f9ec89
- status: draft
- report: switch-ipc-replay-stale-switch-table-targets.md, switch-ipc-replay-orig-index-zero-breaks-labels.md, switch-ipc-replay-uses-final-vreg-values.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces a one-argument call to a snapshotted function, given a constant, with its simulated result, after
inserting the callee's global stores (and the ADD/SUB feeding them) before the call site; returns the number of calls.

**Needs.**
1. The symbol called is the function that was snapshotted (not a pointer variable or nested function of that name).
2. The snapshot's body is the one that runs at link time (not weak or replaced).
3. The found parameter is this call's only argument and is a constant.
4. The simulation computes what the callee computes (widths, signedness, shifts, branches).
5. Each replayed op gets the operand values and types it had when the callee executed it.
6. Inserting keeps every stored instruction index (jumps, switch tables, labels, scopes) on its instruction.
7. Inserted instructions have their own identity (orig_index) and valid fresh vregs.
8. A failed replay leaves the IR unchanged in meaning.
9. A discarded result keeps the stores and drops the call; the result keeps its type.
10. The call's FUNCPARAMs are all removed.

**Checked by.**
1. const_call_fold.c:1104, :1107 (func_cache_token covers nested functions); a static-local pointer of the same name did not match.
2. backend/generators/function.c: body_is_final (weak at definition only).
3. :1114, :1128-1130, :1140.
4. const_call_fold.c: tcc_ir_detect_switch_func (op whitelist), tcc_ir_simulate_switch_func_ex.
5. NOTHING (report: replay-uses-final-vreg-values).
6. switch_insert_before:878-888 for jumps, labels, scopes; NOTHING for switch tables (report).
7. NOTHING for orig_index (report); map_callee_vreg:852 for vregs.
8. NOTHING: :1163 and :1175-1178 `continue` after ops may already be inserted (the call stays, so stores would run twice).
9. :1186, :1190-1199.
10. :1204-1217.

**Tried.**
- 1: `static int (*f)(int) = other;` beside a file-scope `f` (fp.c): lookup missed, no fold.
- 2: gnu_inline body then a real definition (gi.c): tcc rejects it as a redefinition; weak declared after the definition not run.
- 4: char/unsigned short return and global stores (ret.c): same. Narrow parameters (nar.c): the pass did not run.
- 6: asm goto after a replaced call (ag.c) and labels with replay only before the goto (lab_before.c): same.
- 8: no program; emit_replay_op fails only past 64 mapped vregs or on allocation failure, and replays are capped at 64.
- 10: nested calls and a call in a loop (nest.c): same.

**Open.**
- The ASSIGN-from-global (flags 4) path was never reached: loads in the final IR are LOAD, which the detector rejects. It
  records no signedness (switch_func_decode_lval_sym), so it would be suspect if it became reachable.
- Lines 1171-1172, 1178, 1195-1196 never ran.
- A snapshot's Sym for a function-local static was exercised only by st.c (same).
- Interaction of a weak redeclaration after the definition needs two translation units; not tested.

## `tcc_ir_simulate_switch_func_ex`

- hash: c7dec08e58
- status: draft
- report: switch-ipc-replay-store-reads-final-value.md, switch-ipc-replay-uses-final-vreg-values.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns 1 if running the callee snapshot with the constant argument reaches a concrete return value, giving
that value, its btype and the indices of the ops the caller must replay.

**Needs.**
1. The snapshot is the whole meaning of the body: every op and side table that changes a result is modelled.
2. The body is the one that runs (not replaceable at link time).
3. Control is entered only at op 0 and follows the modelled edges.
4. Each JUMPIF reads the operands of the last flag write.
5. ADD/SUB/CMP and the barrel shift are evaluated at 32 bits, with the right signedness per condition.
6. A narrow parameter, register or return value is truncated/extended as the machine does.
7. Each replayed op can be rebuilt with the values its operands had at that step.
8. A replayed narrow load keeps its signedness.
9. Every store, load and volatile access on the path is replayed, in execution order.
10. A register read has a value defined on this path; unknown values never decide a branch or the result.
11. The simulation ends and stays inside the fixed arrays.

**Checked by.**
1. const_call_fold.c: tcc_ir_detect_switch_func (default: fail; barrel via switch_func_decode_barrel). Other side
   tables on ADD/SUB/CMP/STORE: NOTHING
2. function.c:1457 (body_is_final)
3. const_call_fold.c: tcc_ir_detect_switch_func (IJUMP, SWITCH_TABLE, calls, asm fall to default: fail)
4. 774-776, 785 (only CMP is modelled as a flag writer)
5. 645-646, 787-803, 332
6. NOTHING (720 and 668 copy the value unchanged; relies on the IR having explicit SBFX/UBFX, which the snapshot rejects)
7. NOTHING: broken, see report (735 records only pc)
8. NOTHING (sym_btype carries no is_unsigned)
9. 699, 715, 735, 760; order by 654
10. 706, 746, 772, 814
11. 682, 593, 652

**Tried.**
- 1: if-chains with global stores and ADD results: same. Side tables were not enumerated.
- 6: `signed char c = x + 1` and `unsigned short s = x - 10` globals read back after the fold: same.
- 6: short / unsigned char / unsigned short returns of 70000, 510, -1, 255, 128, 65535: same.
- 7: stale.c (reassigned parameter between two stores): hit at -O2 and -Os.
- 7: stale_if.c (reassigned local): same. stale_loop.c (store skipped on later iterations): missed.
- 8: uchar.c (global unsigned char load): missed, the load is a LOAD op, which the snapshot rejects.

**Open.**
- The replay paths for unknown values (693-702, 708-716, 755-761) never ran; I found no C that gives the snapshot an
  ASSIGN from a global. Condition 8 and the unknown-operand half of 7 are untested.
- Loops rarely get a snapshot (hoisted global address, SELECT); the back-edge and step limit were hardly exercised.
- JUMP (780-782) and unsigned or ordered conditions (794-804) did not show as run in any judged program.
- rebuild_sim_env duplicates this function; the two must stay in step.

## `tcc_ir_cache_const_result`

- hash: 775b07f621
- status: draft
- report: const-call-replace-drops-volatile-argument-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records (token -> value, btype) of a constant-returning function in a growable, capped, first-wins cache.

**Needs.**
1. token identifies exactly one function body (nonzero, stable, not reused by a redefinition).
2. value/btype are what every call returns.
3. cache is emptied when the function set changes.
4. Growth never exceeds the allocation.

**Checked by.**
1. line 103 (0 token), function.c: func_cache_token / caller detect_const_result.
2. function.c: tcc_ir_detect_const_result (not in this group); open report const-call-replace-drops-volatile-argument-read covers dropped argument side effects at the replace site.
3. state.c:474 resets count.
4. lines 105, 112-119 (cap clamped to the size limit).

**Tried.**  p3.c (narrow constant returns 200/300/70000/-1 as signed/unsigned char/short, folded at callers): same, 15 of 19 lines ran.

**Open.**  Value narrowing is done by the caller of detect; not read.

## `tcc_ir_lookup_const_result`

- hash: 339b05c05f
- status: draft
- report: const-call-replace-drops-volatile-argument-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 with the cached value/btype for a nonzero token, else 0.

**Needs.**
1. token matches the cache entry for the same function.
2. out pointers valid.

**Checked by.**
1. line 133, same keying as the store.
2. callers (const_call_fold.c:163, irexec.c) pass addresses.

**Tried.**  p3.c: same.

**Open.**  The caller applies btype narrowing; not in group.

## `tcc_ir_switch_func_snapshot_free`

- hash: 06550a6646
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees a snapshot and its ops array; NULL-safe.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  p1.c, p5.c, p6.c: 4/5 lines, same.

**Open.**  nothing

## `switch_func_is_supported_btype`

- hash: d64fa1226e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for INT8/INT16/INT32 return btypes.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  p1.c, p5.c, p6.c: 2/2 lines, same.

**Open.**  nothing

## `switch_func_decode_operand`

- hash: 9016df05df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes a non-lval 8/16/32-bit operand as immediate or plain vreg; else 0.

**Needs.**
1. operand is a value, not a memory reference.
2. btype is at most 32-bit.
3. immediate has the value at the width it is used.
4. the vreg tag is a real vreg.

**Checked by.**
1. line 263.
2. lines 266-268.
3. NOTHING: irop_get_imm64_ex is taken as is, no truncation to btype.
4. lines 275-280.

**Tried.**  p1.c, p5.c: narrow params (signed char, unsigned short) and narrowing assigns inside switch cases, args out of range: same (lines 264, 268, 277, 280 never ran).

**Open.**  No program with an INT8/INT16 immediate not already in range was found; the simulator also keeps narrow vreg values un-truncated after ASSIGN/ADD (only 32-bit wrap in addsub): not shown wrong, because the front end appears to emit explicit narrowing ops that the decoder rejects.

## `switch_func_decode_lval_sym`

- hash: f39a28b2b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes a narrow lval-symref (global load/store) into the sym fields of a snapshot op.

**Needs.**
1. operand is a direct global access of at most 32 bits.
2. the symbol is the object accessed (alias/weak symbols may name one object twice).
3. volatile/atomic accesses are rejected.

**Checked by.**
1. lines 289-295.
2. NOTHING.
3. NOTHING here (flags only copied to sym_flags, line 301).

**Tried.**  out/p6.c s4() (STOREs of constants to int and unsigned char globals, called with constant args): 12/16 lines, same at every level. p1, p5 did not reach it.

**Open.**  Whether a volatile global load/store is replayed once per call; alias symbols; the lval's volatile bit is not looked at in this function.

## `switch_func_decode_barrel`

- hash: cfe37bc313
- status: draft
- report: switch-ipc-replay-orig-index-zero-breaks-labels.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies the barrel-shift annotation of an ADD/SUB/CMP into the snapshot op; 0 for an unknown shift type.

**Needs.**
1. annotation looked up by the quad's orig_index belongs to this quad.
2. type 1-4 is the modelled LSL/LSR/ASR/ROR.
3. a shift with amount 0 for LSR/ASR (encoding of #32) is not mistaken.

**Checked by.**
1. tcc_ir_barrel_shift_at (bounds-checked orig_index).
2. lines 312-314.
3. NOTHING.

**Tried.**  p1.c, p4.c, p5.c: shift-folded adds/subs with LSL, LSR, ASR, ROR inside switch-shaped functions: same; line 314 and switch_sim_barrel never ran (fusion apparently not applied, or constants folded first).

**Open.**  Cannot tell whether the encoding ever carries #32 as amount 0; orig_index 0 on replayed ops is the open report.

## `switch_sim_barrel`

- hash: 977a37b6d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies LSL/LSR/ASR/ROR by amount to a 32-bit value, result sign-extended.

**Needs.**
1. type/amount encoding agrees with the fusion pass.
2. LSR/ASR amount 0 means shift by 0 (not 32).
3. result held as int32 sign-extended.

**Checked by.**
1. NOTHING.
2. NOTHING.
3. line 332.

**Tried.**  p4.c a1-a7 and p5.c f3/f4: function never ran. out/p6.c a1/a2/s3 (p << 3, p << 2 folded into ADD, constant args): 6/10 lines (327-330 not), same at every level.

**Open.**  Whether #32 shifts are encoded as amount 0 in the barrel table.

## `tcc_ir_cache_switch_func`

- hash: f730619435
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores an owned snapshot under a token in the switch cache; frees it on bad token, duplicate or full cache.

**Needs.**
1. cache owns the snapshot afterwards or it is freed exactly once.
2. token unique.
3. capacity bound.

**Checked by.**
1. lines 531, 538, 544.
2. lines 534-541.
3. line 542.

**Tried.**  p1.c, p5.c: same.

**Open.**  Cache lifetime across functions with the same token is the caller's guarantee (func_cache_token).

## `tcc_ir_lookup_switch_func`

- hash: 020141ae61
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the snapshot for a nonzero token or NULL.

**Needs.**
1. token matching.

**Checked by.**
1. lines 553, 558.

**Tried.**  p1.c, p5.c: same.

**Open.**  nothing

## `tcc_ir_free_switch_func_cache`

- hash: d353d85a4d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees every cached snapshot and zeroes the count.

**Needs.**
1. each snapshot freed once.
2. stale pointers never read after the count reset.

**Checked by.**
1. lines 568-570.
2. line 570 (slots not nulled but count reset).

**Tried.**  p1.c, p5.c: same (state.c reset path ran).

**Open.**  nothing

## `switch_sim_set`

- hash: 4ce9555541
- status: draft
- report: switch-ipc-replay-uses-final-vreg-values.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets or adds a vreg value/known flag in a bounded environment; 0 when full.

**Needs.**
1. bound SWITCH_FUNC_SIM_MAX_VREGS respected.
2. update replaces earlier value.

**Checked by.**
1. line 593.
2. lines 586-590.

**Tried.**  p1.c, p5.c: same.

**Open.**  Vreg value at later execution points is the open report switch-ipc-replay-uses-final-vreg-values.

## `switch_sim_get`

- hash: 82aaa9534e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1/2/0 for known/tracked-unknown/absent vreg.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  p1.c, p5.c, p6.c: 6/8 lines, same.

**Open.**  nothing

## `switch_sim_read_src`

- hash: 77c8b782ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads src1 or src2 as known/unknown/fail, applying the barrel shift to src2.

**Needs.**
1. src2 shift applied only when value known.
2. an unknown shifted src2 bails.
3. src1 never carries a shift (CMP/ADD shift lives on src2).

**Checked by.**
1. line 634.
2. line 637.
3. by construction in decode_barrel (bshift on src2 only).

**Tried.**  p1.c, p5.c: same (lines 633-635, 638 never ran).

**Open.**  The not-in-env case returns 0 -> bail: safe.

## `switch_sim_addsub`

- hash: 04a5c63708
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  32-bit wrapped ADD/SUB, sign-extended.

**Needs.**
1. operands are 32-bit values.
2. opcode is ADD or SUB.

**Checked by.**
1. decoded btypes <= 32-bit.
2. caller switch case.

**Tried.**  p4.c, p5.c: function never ran. out/p6.c (ADD/SUB of the constant arg in a1, a2, s3, s4): 3/3 lines, same. out/p2.c (Sonnet's) is unclean (signed overflow in a4), not evidence.

**Open.**  nothing

## `switch_sim_record_replay`

- hash: ffe4b38155
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an op index to the replay list unless 64 are already recorded; 1 on success, 0 when full (trivial).

**Needs.**  none beyond the types (the caller array holds SWITCH_FUNC_SIM_MAX_REPLAY ints).

**Checked by.**  line 652 (cap); const_call_fold.c: tcc_ir_opt_switch_call_replace declares `int replay_indices[SWITCH_FUNC_SIM_MAX_REPLAY]`.

**Tried.**  p6, p9, p11 (30 replayed stores, cap not reached) judged "same".

**Open.**  nothing.

## `tcc_ir_simulate_switch_func`

- hash: 6093184dc1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  One-line wrapper: pure fold with no replay (trivial).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed; passes NULL replay so side-effecting snapshots bail. It has no caller in the tree (dead code), so no program runs it.

**Tried.**  nothing; the pass itself calls the `_ex` form. Opus verification: the function has no caller in the tree (grep: only its definition, const_call_fold.c:831, and the prototype, opt.h:438); tcc_ir_opt_switch_call_replace calls tcc_ir_simulate_switch_func_ex. No program can run it.

**Open.**  unreachable: no caller in source/ (rechecked 2026-12-10: definition const_call_fold.c:831, prototype opt.h:438; tcc_ir_opt_switch_call_replace, const_call_fold.c:1148, calls tcc_ir_simulate_switch_func_ex), dead code.

## `map_callee_vreg`

- hash: f6f5538091
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the caller temp that stands for a callee vreg, allocating a fresh TEMP on first use; -1 when 64 are mapped (trivial: bail on -1, all callers check it).

**Needs.**
1. A -1 return is never a valid vreg encoding, and callers check it.
2. A fresh temp is a valid TEMP for the caller's later passes (live-interval tables sized for `next_temporary_variable`).

**Checked by.**
1. lines 850-851; callers at 909, 928, 972, 977 (emit_replay_op) test `< 0`.
2. NOTHING in this function (assumes later passes size their tables from next_temporary_variable).

**Tried.**  p4, p10, p12, p13, q1, q2 never reached it (plain global reads load as TCCIR_OP_LOAD). out/rw3a.c (rework 3, 2026-12-10), `same`: a noinline if-chain dispatcher `step(int v)` whose arms post-increment globals (`gc = ga++ + gb++; return 10;`, `gc = gb++ - ga++; return 20;`, `ga++; return 30;`), called with constants. A post-increment loads the global as `T0 <-- GlobalSym DEREF [ASSIGN]` (the lval-symref ASSIGN form, flags 4), unlike a plain read, which stays TCCIR_OP_LOAD; the three globals sit in three sections (.data, .bss, `.data.gc`) so global_base_share does not turn the stores into STORE_INDEXED, and the if-chain avoids the SWITCH_TABLE the detector refuses. Each call is folded to its constant with the ASSIGN/ADD/SUB/STORE ops replayed before it; output matches the hosts. 10 of 11 lines ran (not 851, the map-full bail).

**Open.**  The SWITCH_FUNC_SIM_MAX_VREGS overflow (line 851) was not reached.

## `switch_insert_before`

- hash: edf80866f4
- status: draft
- report: switch-ipc-replay-stale-switch-table-targets.md, switch-ipc-replay-orig-index-zero-breaks-labels.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Shifts the instruction array up and inserts new_q at before_idx, bumping jump targets >= before_idx, then calls tcc_ir_frame_scope_insert.

**Needs.**
1. Array capacity for one more instruction.
2. Every JUMP/JUMPIF target >= before_idx moves by one.
3. Every other held instruction index (switch tables, labels, scope, orig_index) moves or stays valid.
4. A jump targeting before_idx itself should land on the replayed op or on the call, as the caller intends.

**Checked by.**
1. lines 862-870 (doubling; a failed realloc returns 0 but loses the old pointer only on OOM).
2. lines 875-887 (k != before_idx skips the inserted op, which is never a jump).
3. frame/label/scope by tcc_ir_frame_scope_insert; switch tables: NOTHING (open report); orig_index: NOTHING (open report).
4. NOTHING; targets equal to the call index move past the replayed ops. A jump to the call cannot occur since FUNCPARAMVAL precede it.

**Tried.**  p11: 30 replayed volatile stores x 6 call sites in a loop with forward jumps: realloc and jump patching ran (20 of 21 lines), "same". Switch tables are the known report.

**Open.**  Point 4 not constructed.

## `build_caller_src1`

- hash: 06e1d374eb
- status: draft
- report: switch-ipc-replay-uses-final-vreg-values.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the caller operand for src1: immediate, else the sim env's known value, else a mapped caller temp.

**Needs.**
1. A vreg's inlined value is the value at that execution of the op.
2. Immediate truncated to the use width.
3. An unmapped vreg was defined by a replayed op earlier.

**Checked by.**
1. NOTHING: sim_env is the end-of-simulation env (rebuild_sim_env stops at RETURNVALUE); open report.
2. line 898/905 `(int32_t)` cast and btype passed in; irop_make_imm32 stores the low 32 bits.
3. map_callee_vreg gives a fresh, never-defined temp otherwise (NOTHING checks the def exists).

**Tried.**  p9, p11 only reach the immediate STORE path (lines 896-899 ran, 903-912 never).

**Open.**  Point 3: a vreg unknown at its use but never replayed-defined (cannot occur after the sim's read_src == 0 bail, since the sim checks reads).

## `build_caller_src2`

- hash: a52b1fd302
- status: draft
- report: switch-ipc-replay-uses-final-vreg-values.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Same as src1 for the second operand, folding a recorded barrel shift when the value is known.

**Needs.**
1. Value read at that execution (same as src1).
2. An unknown shifted src2 is rejected (replay carries no annotation).

**Checked by.**
1. NOTHING (open report, same final-env root).
2. switch_sim_read_src line 637 returns 0 and line 925 `r != 2` fails.

**Tried.**  p13 (`h2 = ga + gb`) `missed`. out/rw3a.c (rework 3, 2026-12-10), `same`: a noinline if-chain dispatcher `step(int v)` whose arms post-increment globals (`gc = ga++ + gb++; return 10;`, `gc = gb++ - ga++; return 20;`, `ga++; return 30;`), called with constants. A post-increment loads the global as `T0 <-- GlobalSym DEREF [ASSIGN]` (the lval-symref ASSIGN form, flags 4), unlike a plain read, which stays TCCIR_OP_LOAD; the three globals sit in three sections (.data, .bss, `.data.gc`) so global_base_share does not turn the stores into STORE_INDEXED, and the if-chain avoids the SWITCH_TABLE the detector refuses. Each call is folded to its constant with the ASSIGN/ADD/SUB/STORE ops replayed before it; output matches the hosts. 10 of 12 lines ran: the immediate src2 of `T1 <-- T0 ADD #1` (r == 1) and the tracked-unknown src2 of `T4 <-- T0 ADD T2` (r == 2, mapped to a caller temp).

**Open.**  Lines 926 (switch_sim_read_src fails) and 929 (map full) not reached; a src2 read of an unseen vreg is refused by the simulation before replay.

## `emit_replay_op`

- hash: bcdc9c9a05
- status: draft
- report: switch-ipc-replay-orig-index-zero-breaks-labels.md, switch-ipc-replay-stale-switch-table-targets.md, switch-ipc-replay-uses-final-vreg-values.md, const-call-replace-drops-volatile-argument-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Builds one caller-side IR op (ASSIGN load/copy, STORE to a global, ADD, SUB) from a callee snapshot op, mapping callee vregs to fresh caller temps and inlining known values, and inserts it before the call.

**Needs.**
1. Every operand has the value the callee op had at that execution (known value inlined = value at that point, not at return).
2. A load keeps its width and signedness (btype and is_unsigned of the source symref).
3. A store keeps its width (btype of the symref) and a constant is truncated at that width.
4. Callee vreg -> caller vreg map is injective and fresh temps do not collide with live caller vregs.
5. Any failure returns 0 before the IR is changed (no partial change of the pool is harmful).
6. Insertion moves every held instruction index (jumps, labels, scopes, switch tables) and gives the op a unique orig_index.
7. The symref's sym/addend/flags are those of the callee op (alias or canonical symbol identical to the callee's object).
8. ADD/SUB with a shifted src2 is replayed with its shift (barrel).

**Checked by.**
1. NOTHING (known report: uses-final-vreg-values)
2. NOTHING: irop_make_symref (line 955, 968) never sets is_unsigned; but narrow loads are IR op LOAD, which the snapshot rejects, so ASSIGN-load with a narrow btype never reached (no program got line 954-955 to run)
3. line 966/968 (btype from snapshot); constants go through irop_make_imm32 with that btype; codegen truncation is not here
4. line 852 (next_temporary_variable++), map at 845-857
5. lines 984-985 return before insertion; but pool entries already added by tcc_ir_pool_add_symref at 954/967 stay (harmless)
6. NOTHING in this function: switch_insert_before 875-888 fixes JUMP/JUMPIF only (known reports: stale-switch-table-targets, orig-index-zero)
7. NOTHING (symbol taken from the snapshot; tcc_ir_pool_add_symref canonicalizes)
8. build_caller_src2 line 919 (switch_sim_read_src applies bshift; unknown shifted src2 bails 637)

**Tried.**
- 1: only the known report.
- 2: i2.c, f1.c, h1.c, i1.c: narrow loads never reach the snapshot (LOAD op or STORE_INDEXED/fused deref reject it): missed.
- 4: m1.c, 150 calls with temps in one caller, same.
- 6: j1.c hits only through a switch in the caller (the known switch-table report); k1.c the same program with an if-chain: same. Loops and branches around replayed calls (j2.c): missed, not run (snapshot rejected).
- 7: not tried (no alias program reached the replay).
- 3, 8: e1.c, e2.c, d*.c: only 38/44 lines ran, constant narrow stores there agree with hosts at all levels.

**Open.**  Weak: replay needs a one-parameter callee whose final IR holds only ASSIGN/STORE/ADD/SUB/compare with an ASSIGN-form global load (`calls++` shape); most programs I wrote were rejected by the snapshot (LOAD, STORE_INDEXED, fused deref operands) and "missed". Lines 954-955 (LOAD form), 971, 991-992 never ran. Alias-symbol, unsigned narrow load, and replay inside loops are unchecked.

## `tcc_ir_detect_const_result`

- hash: c4948a15a2
- status: draft
- report: const-call-replace-drops-volatile-argument-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 and the constant value and btype when the function body is only register ASSIGNs of immediates followed by a RETURNVALUE of an immediate, or of the vreg that the ASSIGN just before it set to an immediate (at most 4 non-NOP ops). Otherwise it returns 0.

**Needs.**
1. Every op before the first RETURNVALUE is a NOP or an ASSIGN to a plain vreg (no lval, no llocal). That makes the body straight-line, with no loads, stores, calls or jumps, so the result does not depend on the arguments.
2. The ASSIGN that is found for the returned vreg is the last write to it. Nothing between it and the return redefines it.
3. The returned immediate has the function's return type, or the caller converts it. Narrow types (uchar/schar/short/bool), 64-bit values, and float/double are the ones at risk.
4. The returned operand is not an lval or llocal, so no memory read is hidden in it.
5. The immediate read from the pool (irop_get_imm64_ex, tcc_ir_op_src1_imm) has the btype that is reported with it.
6. The function cannot be replaced at link time (weak) and has no side effect that is dropped when a call is folded: volatile argument reads at the call site, stores, calls.
7. The scan reaches the first RETURNVALUE, so ops after it are dead.

**Checked by.**
1. const_call_fold.c:41-55: the switch returns 0 for any op that is not NOP, ASSIGN or RETURNVALUE. Line 44 checks that the ASSIGN dest is not an lval or llocal and is a vreg.
2. const_call_fold.c:77-96: the backward scan looks only at the instruction directly before the return, so there is nothing in between. It returns 0 when that instruction is not the matching ASSIGN.
3. NOTHING in this function. It copies the raw immediate and btype. The conversion has to come from the frontend or from the caller (function.c: tcc_ir_cache_const_result and its use). I did not read that code.
4. const_call_fold.c:63.
5. const_call_fold.c:69 and 89: the btype comes from the same operand as the value.
6. NOTHING in this function. The volatile-argument case is already reported (const-call-replace-drops-volatile-argument-read.md). Weak is covered by the caller, if at all.
7. const_call_fold.c:31 and 51: the loop stops at the first return.

**Tried.**
- 3: uchar/schar/short/ushort/_Bool returns of 300, 200, 70000, -1, 256 and 2, both as immediates and through a local variable: a1.c, b1.c, b2.c. All same.
- 3: float/double/long long/unsigned long long returns, including int to float, int to double and unsigned to 64-bit conversions: a2.c, a4.c, b1.c. All same.
- 3 and 5: a 64-bit or float/double parameter assigned and returned (c1.c h1-h4), plus signed/unsigned char variants (h7, h8). Same, but most of these bodies were folded to RETURN-imm before this function ran, so it saw the immediate path.
- 6: weak function, a function that stores through a volatile pointer, a function pointer call, and a call before the definition: a3.c, c1.c. Same. The weak function may not have been folded at all.
- 2: only a parameter overwritten (a3.c p, s; b1.c f8). Same.
- Folded results used in later arithmetic and shifts (c2.c): same.

**Open.**
- The vreg path (lines 73-92) only ran partly: lines 75 and 81 and the failure exits 92 and 95 never ran in any program.
- Lines 23, 35, 45, 59 and 64 were not reached either. Most functions were already reduced to RETURN-imm before this function ran.
- Not reviewed: function.c, the code that uses the cached value, and how it converts to the return type (condition 3). That is the likeliest place for a narrow-width bug.
- Weak or interposable functions at link time (6) were not tested properly.

## `rebuild_sim_env`

- hash: e4e3c9346e
- status: draft
- report: switch-ipc-replay-uses-final-vreg-values.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Re-simulates the callee snapshot `snap` from entry on `arg_value` to `RETURNVALUE`, populating `env` with each vreg's known/unknown state at the end of the simulated execution for `emit_replay_op`.

**Needs.**
1. `snap` and `env` are valid, `snap->ops` contains only `NOP`, `ASSIGN`, `STORE`, `ADD`, `SUB`, `CMP`, `JUMP`, `JUMPIF`, `RETURNVALUE`, and `step_limit` bounds loops.
2. Each `switch_sim_set` succeeds within `SWITCH_FUNC_SIM_MAX_VREGS`.
3. `ADD`/`SUB` and `CMP`/`JUMPIF` semantics match `tcc_ir_simulate_switch_func_ex` (32-bit wrapped `switch_sim_addsub`, signed/unsigned 32-bit `flag_lhs`/`flag_rhs`, `has_flags` set).
4. Every replayed op in `emit_replay_op` needs the operand values that held at that op's step, NOT at `RETURNVALUE`.

**Checked by.**
1. `rebuild_sim_env:1011-1084` checks `step_limit`, `pc` bounds, and returns 0 on any unsupported op.
2. `rebuild_sim_env:1006` checks `switch_sim_set` for `param_vreg`; lines 1021, 1026-1027, 1043-1045 rely on prior `tcc_ir_simulate_switch_func_ex` having succeeded with the same `env` capacity.
3. `rebuild_sim_env:1033-1081` uses `switch_sim_read_src`, `switch_sim_addsub`, `has_flags`, and the same 10 `TOK_*` comparisons on `(int32_t)`/`(uint32_t)` as `tcc_ir_simulate_switch_func_ex`.
4. NOTHING — `rebuild_sim_env` runs the simulation all the way to `RETURNVALUE` before `emit_replay_op` reads `env`, overwriting earlier values of reassigned vregs (open report `switch-ipc-replay-uses-final-vreg-values.md`).

**Tried.**
- `out/t26_sim2.c` (`same`, 39/63 lines of `rebuild_sim_env` covered cleanly without hitting the already-reported reassigned-vreg bug).

**Open.**
- Lines 1007, 1019-1021 (LOAD replay), 1025-1031 (unknown ASSIGN), 1045, 1058 (`JUMP`), 1067-1077 (`JUMPIF` variants other than `TOK_EQ`), 1083, 1086 were not exercised by `t26_sim2.c`.
