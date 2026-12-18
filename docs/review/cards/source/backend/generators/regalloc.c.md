# source/backend/generators/regalloc.c

## `tcc_ir_backend_fold_pure_forward`

- hash: 947827f087
- status: draft
- report: pure-forward-return-not-call-result.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  A function whose body only hands its parameters, untouched, to one direct call of an ABI-identical signature and returns what that call returns loses its arguments: the argument instructions before the call become NOPs, the first FUNCPARAMVAL becomes the call's FUNCPARAMVOID with argc 0, `push_arg_regs` is cleared and `ir->pure_forward` is set so the call is emitted as a branch to the callee.

**Needs.**
1. The callee expects every argument where this function received it: same call convention, neither side variadic, no hidden sret or static-chain argument, the same parameter count, and every parameter and the return type of the same ABI class.
2. Every parameter is handed to the call exactly once, in its own position, as received.
3. The value the function returns is the call's own result.
4. Nothing else in the body changes a parameter, an argument register, or memory the callee reads.
5. A struct parameter's home slot holds exactly the incoming words, each written once, so the argument the call is handed is the incoming value.
6. The arguments are still in place when the call is emitted: the prologue moves nothing, and the frame is gone before the branch.
7. The call is emitted as a branch; a real call would build its own outgoing arguments, which the rewrite has removed.
8. The rewrite leaves a well-formed call site: one FUNCPARAMVOID with argc 0, and no instruction that still names a dropped operand.
9. The bitmaps fit: at most 32 parameters, at most 64 words in one home.

**Checked by.**
1. 182, 185-186, 244, 246-251, with pf_abi_same (129-142), which compares only the size of two integers — what AAPCS does with them.
2. 227, 262-273, with pf_arg_is_param (145-160).
3. 230-234 — not enough: it compares the returned operand with the call's dest by vreg, and `irop_get_vreg` answers -1 for any operand with no vreg, so a constant or an address return matches a call whose dest has no vreg. Report: pure-forward-return-not-call-result.md.
4. 193-226 (only NOP, FUNCPARAMVAL, FUNCPARAMVOID, STORE, LOAD, the one call and the one return), 227 (the return follows the call).
5. 277-288 (nstores and nloads equal the home's words), 289-336 (every store is one home word, written once, from the register or the incoming stack word the callee reads).
6. NOTHING.  The pass relies on every use of a parameter being NOPed (346-357), which leaves the parameter vregs dead so the prologue emits no parameter move, and on 365 clearing `push_arg_regs`.
7. NOTHING.  `tcc_ir_backend_analyze_leaf_and_tail_calls` (regalloc.c:434) grants the branch and `tcc_ir_codegen_generate` takes it back (codegen.c:4258, 4398, 4418).
8. 338-357, 358-364.
9. 188, 260, 282.

**Tried.**
- 6 and 7: 27 wrappers in out/a1_scalar.c, out/a2_structs.c, out/b1_shapes.c and out/c1_abi.c, compiled at -O1, -O2 and -Os and disassembled — register, stack, home, split (r3 plus stack), in-place split (`push_arg_regs`) with parameters after it, a 12-word struct as the first parameter, an 8-aligned struct, a 13-byte struct, 64-bit and double scalars, a long long as the second parameter (r1 skipped), complex parameters.  Every wrapper that folded is a single `b.w` with no prologue; out/a1_scalar.c, out/a2_structs.c and out/c1_abi.c judged "same" (81, 119 and 121 of 148 lines).
- 7: the three vetoes need a frame, a forced frame pointer, or a call that still has stack arguments.  Under the judge's `-fno-pic -mfloat-abi=soft` no wrapper produced one: the frame is recomputed from the IR, so the NOPed homes leave nothing, and `text_and_data_separation` is 0, so codegen.c:4273 reserves no R9 save area.
- 2 and 5: out/d2_nearmiss.c — swapped arguments, a modified parameter, a narrowed argument, a callee with another parameter count, a variadic callee, an indirect callee, two calls, two returns, a struct return, a struct member instead of the struct — all right; the one wrong line there is the report's.
- 2: out/d1_narrow.c — same-width parameters of different signedness, short, `_Bool`, a 64-bit constant, a pointer and an int — "same" (87 of 148 lines).
- 9: out/f1_guards.c — 33 parameters, a function with no call, a function with no parameters, an extra local store — "same" (79 of 148 lines).

**Open.**
- 298, 309, 313, 317 and 335 never ran: from C a wrapper whose home words are not all written is refused by the count at 288 first, so the store matcher was only exercised in its passing direction.
- 283 is unreachable: a home has at most 4 register words and 4 stack words.
- 255 is dead under `-fno-pic`: `text_and_data_separation` is 0 there.
- Nothing was run under `-mfloat-abi=hard` (the judge builds soft float); regalloc.c:434 does not repeat the hard-float return test that 443 makes, though a folded callee returns in the same register.
- 189 was not reached: `parameters_count` is an int8_t (params.c:171), so 128 and more parameters wrap, but a wrap to a small value cannot pass 227 because `nparams` is a real count; no 130-parameter wrapper was judged.
- out/b1_shapes.c was rejected by the judge (clang does not accept the nested function in it); its wrappers were read in the disassembly only.  A nested function in a wrapper raises `nested_tramp_floor` and would give the veto of need 7 a frame, but it could not be judged.
- `_Complex` parameters (out/c1_abi.c, fF and fG) are not folded: pf_arg_is_param wants a STRUCT operand for IR_PF_HOME and a complex argument is not one.  A missed optimisation, not wrong code.

## `compute_stack_layout`

- hash: 65a2270844
- status: draft
- report: frame-relayout-drops-array-named-by-its-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: reports

**Says.**  Computes the final frame size `loc` (lowest offset any operand, spill slot, capture, static-chain slot or reserved area needs), compacts spill slots, runs move coalescing, then copies the allocation into the IR intervals and builds the stack layout.

**Needs.**
1. Every frame slot an operand addresses (STACKOFF, local, llocal, inside or one past a frontend object) lies at or above the final `loc`.
2. Every spill slot of an interval that is still referenced lies above `loc`; a slot zeroed as dead (994) is really unreferenced, including as MAC/indexed accumulator and by inline asm.
3. Vreg-backed operands are sized by their allocation, not by the frontend watermark.
4. Captures, the static-chain slot, the variadic area, apply-args block and trampolines stay inside the frame (ra_reserved_frame_floor).
5. Offsets are re-scanned after move coalescing and jumpif-drop, since those rewrite operands.
6. Nested-function frames keep all frontend offsets (nested / has_nested_chain).
7. The weights array covers every interval (indexed by interval number, size next_interval_index+1) and every vreg index it counts is in range.
8. Live-vreg bitmap covers every vreg position that can be tested at 992.

**Checked by.**
1. 875-890 and 1043-1045 / 1116-1118 (scans); the one-past-end case is the open report frame-relayout-drops-array-named-by-its-end.md (885-888).
2. 975-981 handles the accum for MAC and indexed ops; 991-996 zeroes the dead ones. The bitmap only counts operands the ops' has_dest/src1/src2 flags name: NOTHING shows INLINE_ASM operands beyond those flags are included (asm-effects class: no guard named).
3. 875 (vreg < 0 only, unless nested), 1024-1041, 1099-1114.
4. 920-922, 1049, 1059, 1128, 906-913.
5. 1068-1129.
6. 857, 875, 933-936, 1049, 1071-1079.
7. 806-835 (spill_slot_ref_index range checks); the o0 branch at 926 allocates nv+nt+np+1 entries but the compactor reads weights by interval index (tccls.c:233, i < next_interval_index), which nothing here bounds by that count: NOTHING.
8. 944-947, 952 (size (max+2)*4/8 bytes: bit index max*4+3 <= byte (max*4+3)/8 fine).

**Tried.**
- 2 (asm): out/a.c, b.c, e.c, k.c: asm memory operands naming an array, struct member, lone local, `*p`, "+r" with "memory": same, all levels.
- 1/4: out/c.c complex locals, g.c one-past-end pointer loops, VLA, small arrays, h.c nested functions capturing array/param/local, 3 deep: same (h.c, i.c needed hand-stated output).
- 4: d.c dead nested functions capturing params; f.c variadic, struct by value, >6 live values over calls: same.
- 2/5: j.c MLA-feeding accumulators, indexed stores with spilled accumulators, dead arrays: same.
- 7: o0 and -O1+ both ran line 926 in every program, no crash.

**Open.**  Lines no program reached (verification re-judge 2026-12-15, union of all 11): 969 (type-0 vreg), 1041 (vreg-backed operand with no slot, pre-coalescing), 1114 (same, post-coalescing), 1145 (32 KiB error). The rest ran: 888 (f.c, g.c), 904/907/913 and 938-939 (h.c), 994-995 dead-spill zeroing (d.c, h.c), 1127 post-coalescing raise (f.c); all same. Compactor: it reads weights[0..next_interval_index-1] (tccls.c:233); whether next_interval_index can exceed nv+nt+np+1 at -O0 (regalloc_phi.c:573 adds a temp interval) is not shown. tcc_ir_frame_object_at not read. Carried over from the old card (2026-12-07): apply_args was not attacked; `tcc_ir_avoid_spilling_stack_passed_params`, move coalescing, `tcc_ir_register_allocation_params` and the stack layout build were not reviewed.

## `run_post_alloc_passes`

- hash: ddf87557a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Runs the post-allocation summaries and body elisions, then re-derives `leaffunc`, `tail_call_only` and the keep-tokens flag from the final IR.

**Needs.**
1. Summaries describe a body at least as effectful as the one finally emitted.
2. Every pass that discards the frame (`loc = 0`) leaves no instruction that uses a frame slot.
3. `leaffunc = 1` only if nothing emitted clobbers LR without saving it (calls, APPLY, asm, hidden libcalls).
4. Setting `leaffunc = 1` after allocation does not leave a live value in LR or the return address unsaved.
5. `tail_call_only` stays set only if a real branch-emitting call remains.
6. Upgrade: the call is the last act on its path, and every other path to the end still gets an epilogue.
7. Upgrade: the callee's result is already where, and as wide as, this function returns it.
8. Upgrade: no frame, stack argument, static chain, canary, variadic area or LR-clobbering asm is lost by branching.
9. Inline machine calls in a tail-call-only function are not emitted as tail branches.
10. Keep-tokens: a body replayed at end of TU parses the same there.

**Checked by.**
1. Order: lines 1215-1222 run before the elisions at 1238-1276.
2. NOTHING here; left to each pass (1240-1275).
3. 1308-1337 for calls, APPLY, complex FP and asm. Other backend libcalls: NOTHING here (codegen.c not fully read).
4. `arm_regalloc.c: arm_target` allocates r0-r12 only.
5. 1347-1356, but it counts `__tcc_dmb` and inline machine calls, which line 1374 (`tcc_ir_call_clobbers_nothing`) excludes: doubtful. `codegen.c` repeats the same test.
6. 1391 (`ir_call_is_tail_positioned`); other returns: `codegen.c` emits the epilogue on `num_return_jumps` or `epilogue_branches`. A jump to a NOP between the call and the return: NOTHING.
7. Hard float: 1392 (`ir_tail_call_returns_hard_float`); narrower return type: NOTHING here (relies on conversion ops in the IR).
8. 1366-1368; `codegen.c` vetoes stack arguments, frame and frame pointer.
9. NOTHING here (`arm-thumb-call.c:3189` sets `tail_call_pending` for any call reaching it).
10. 1292-1305.

**Tried.**
- 2: `i.c` (variadic and local-array bodies), `k.c`, `q.c`: no difference attributed to this function.
- 3: `h.c` (complex, 64-bit division, soft double after a call): same.
- 5: `a.c`, `d.c` (`__sync_synchronize` before a call to an empty function): same; lines 1349-1356 never ran.
- 6: `c.c` (switch, computed goto, early returns), `e.c` (upgrade ran, with early returns, loop, switch): same.
- 7: `b.c` (signed char, unsigned short, _Bool and short returns of a wider call): same; upgrade did not run.
- 9: `g.c` (inline atomics, dsb/isb before a tail call), `j.c` (upgrade ran, with barriers and inline atomics): same.

**Open.**
- Lines never run by any program judged with coverage: 1250, 1255, 1260, 1265, 1330-1334, 1339, 1349-1356, 1381-1382. The leaf re-check's success path and the stale tail-call clear are untested.
- The bodies of the called summary and elision passes were not reviewed, except `noreturn_collapse` and `returnvalue_merge`.
- 6 (jump to a NOP) and 5 were not forced.
- k.c, l.c, m.c, n.c, p.c (o0, copysign/copysignf returns 0): not a compiler bug. The judge's target headers
  (`tests/ir_tests/libc_includes/math.h`) do not declare `copysign`/`copysignf`, so the call is an implicit `int`
  declaration (UB; tcc warns without -w): the result is read from r0 and converted with `__aeabi_i2d`. The pointer call
  in m.c goes through a correctly typed pointer. The report `copysign-direct-call-returns-zero.md` is rejected.

## `ir_tail_call_returns_hard_float`

- hash: 9de76d630e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 when the call destination's btype is FLOAT32 or FLOAT64 (meaning a tail-return would require s0/d0 rather than R0), 0 otherwise.

**Needs.** (none — trivial lookup on the IR operand's btype field)

**Checked by.** (none)

**Tried.** r3_1.c entered the function (3 of 6 lines) but the guard at L52 returned 0 (soft-float configuration); the btype check at L54–56 never ran. All other programs did not run the function at all. No program produced a hit.

**Open.** The btype check (L54–56) was never exercised on a real hard-float call destination; no program produced a tail-positioned call whose destination had FLOAT32/FLOAT64 btype with TCC_FP_ARGS_IN_FP_REGS true.

## `pf_abi_same`

- hash: 5daca4892f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 when two types have identical ABI placement (same register or stack position for parameters/return), 0 otherwise.

**Needs.**
1. For non-struct, non-float, non-void, non-complex scalar types, equal `type_size` implies identical ABI placement.

**Checked by.**
1. NOTHING — the function itself uses `type_size` equality (L141) as the test; no external check validates that size equality suffices.

**Tried.** r1_2.c (8 of 11 lines), r2_1.c (7 of 11), r3_2.c (8 of 11), r3_5.c (7 of 11) reached the function; none produced a same-size-but-ABI-different scalar pair. All verdicts "same".

**Open.** The scalar-size path (L141) was never exercised with types of equal size but different ABI class (e.g. pointer vs int on a target where they differ). The complex-mismatch path (L133) and void path (L137–139) were not exercised.

## `pf_arg_is_param`

- hash: a79db93563
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 when an IR operand is exactly the representation of parameter `f` as received by this function, 0 otherwise.

**Needs.** (none — trivial classification lookup on operand tag/vreg/flags)

**Checked by.** (none)

**Tried.** r1_2.c (5 of 12), r2_1.c (4 of 12), r3_2.c (10 of 12), r3_5.c (7 of 12) reached the function; all verdicts "same". The IR_PF_HOME case (L154–156) and default case (L157–158) were not exercised.

**Open.** The IR_PF_HOME branch was never exercised (no program produced a local-home struct forwarding shape); the default branch was never exercised.

## `ir_asm_clobbers_lr`

- hash: b3ce1a7af9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 when any inline asm statement in the function has clobber_regs[14] set (clobbers LR), 0 otherwise.

**Needs.** (none — trivial lookup on the clobber_regs array)

**Checked by.** (none)

**Tried.** All programs reached the function (3–4 of 5 lines); the clobbering return path (L377–378 returning 1) was never exercised. r4_4.c ran L377 but L378 did not run (clobber_regs[14] was false). All verdicts "same".

**Open.** No program used inline asm that clobbers LR.

## `ir_call_makes_nonleaf`

- hash: f98b74b1d8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 when a call clobbers LR and does not save it itself (making the caller a non-leaf), 0 otherwise.

**Needs.** (none — pure delegation to tcc_ir_call_clobbers_nothing and tcc_ir_call_saves_lr_itself)

**Checked by.** (none)

**Tried.** All programs reached the function (2 of 2 lines ran in every verdict); all verdicts "same".

**Open.** nothing.

## `tcc_ir_backend_analyze_leaf_and_tail_calls`

- hash: ea21f1d8b9
- status: draft
- report: pure-forward-return-not-call-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets ir->leaffunc (no LR save needed) and ir->tail_call_only (the one call is the function's last act, so it can become a branch).

**Needs.**
1. Every call that clobbers LR (and does not save it itself), BUILTIN_APPLY, complex FP (libcall) and an asm that clobbers LR clears leaffunc.
2. tail_call_only needs exactly one real call, and it must be in tail position: only NOPs after it, not a jump target, and the returned value is exactly the call's result.
3. No tail call when the frame is needed afterwards: variadic caller, push_arg_regs, static chain, stack protector.
4. Hard-float returns are not tail-called through a soft helper.
5. VFP-transfer and inline machine calls count as no call.
6. pure_forward path: the wrapper must really return the callee's result (and call_count == 1).
7. Callee args that live in the caller frame (stack args, address of a local) stay valid; frame/stack guards in codegen.

**Checked by.**
1. 400-418 (call, apply, complex FP), 423-427 (asm LR clobber; only via the clobber list)
2. 441-443, regalloc.c: ir_call_is_tail_positioned 79-124 (call_vr >= 0 && call_vr == ret_vr, 86 jump target, 114-121 trailing NOPs)
3. 431-432, 441
4. 443 / ir_tail_call_returns_hard_float 50-57
5. ir_call_is_tail_positioned 71-77, tcc_ir_call_clobbers_nothing
6. NOTHING (434-438 takes call_count == 1 and says nothing about the return operand: known report)
7. NOTHING here; left to codegen guards (not reviewed)

**Tried.**
- 6: `int f(int x){ return (g(x), 3); }` at -O1 returns g(x) (t7.c, hit; the open report). The same shape with a store before the call (no pure_forward) is correct (t8.c: constant, truncating/widening returns, compare, address return).
- 7: t1.c, t2.c, t6.c: arrays and arguments of the caller passed to a tail callee that uses deep stack; 5, 6 and 8-argument callees from callers with 2, 5, 6 arguments; byval struct; VLA: same. (t6.c is judged `o0`, but only its last line differs: `%p` of a null pointer prints `(nil)` with glibc and `0x0` with newlib; every number agrees, not a bug.)
- 2: t4.c: 15 shapes where the return merges several values (if/else, loop, switch, goto): same. t3.c: sret struct, long long, char narrowing, variadic callee and caller, double -> float: same.
- 1: t11.c (stated output) is judged `o0`: tcc -O0 exits 1 after `8 3`, in `fb`, whose asm runs `bl hh` without naming "lr" (also `fb2`): the program's own fault, since the clobber list is the only source (see Open), not a bug. Its `// expect: 12` is wrong too: `r` ("+r") cannot live in r0, a clobbered register, so `fb(4)+3` is 8; with "lr" added to both clobber lists tcc -O0 and -O1 print `4 5 8 3 8 9` (verifier run).
- 1: t5.c complex float/double with a tail call, __sync_synchronize/atomic around a call: same. t12.c asm with `bl` and "lr" clobber, tail and non-tail: same.
- 3: t9.c with -fstack-protector-strong: same.
- 4: t10.c hard-float returns of float/double, libm calls, soft conversion: same.

**Open.**
- 409-410 (BUILTIN_APPLY) never ran: not tried.
- 445-446 (the tail upgrade) seldom ran in my programs (t4, t5 reach 441 but not always 445), so the tail-position check is only weakly exercised.
- Asm that contains `bl` but does not name "lr" in the clobbers is treated as a leaf by design (the clobber list is the only source).
- Not reviewed: the codegen guards that veto a tail call (point 7).

## `ra_reserved_frame_floor`

- hash: e4e072ad86
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Lowers `loc` to the minimum of -28 (variadic save area), apply_args_offset, and nested_tramp_floor, ensuring reserved frame regions are not lost.

**Needs.**
1. -28 is the correct minimum offset for the variadic save area on the target.
2. tcc_state->apply_args_offset correctly represents the __builtin_apply_args block's lowest byte.
3. tcc_state->nested_tramp_floor correctly represents the nested-function trampoline area's lowest byte.

**Checked by.**
1. NOTHING.
2. NOTHING.
3. NOTHING.

**Tried.** All programs reached the function (5–6 of 8 lines). The variadic floor (L465) ran in r1_6.c but loc was already at or below -28. The apply_args floor (L467) and nested_tramp floor (L469) were never exercised. All verdicts "same".

**Open.** The apply_args_offset floor and nested_tramp_floor floor paths were never exercised. The -28 constant was not verified against the actual target ABI.

## `compute_min_stack_ref`

- hash: ab45dcab7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Lowers `loc` to the lowest frame offset named by any IR operand (or inline-asm SValue), then to the variadic / apply_args / nested-trampoline floors, so the frame covers every named slot.

**Needs.**
1. Every operand slot of every live instruction is scanned (dest, src1, src2, and the 4th pool slot of MLA/UMAAL/FMA/SMLA*).
2. Every frame reference is a STACKOFF operand; other forms (SValues in inline asm) are covered separately.
3. The offset of a STACKOFF operand is its lowest byte (stack grows down, so min offset = start).
4. Struct-typed STACKOFF operands read the offset from aux_data (irop_get_stack_offset), not imm32.
5. Slots allocated for spills exist before the scan (the call at regalloc.c:1435 runs after allocation).
6. Reserved blocks no operand names (variadic save area, apply_args, trampolines) are held by the floor.
7. The scan is rerun after any later pass that can introduce a new frame reference.

**Checked by.**
1. NOTHING for the accumulator slot: loop at 485 covers 3 operands only (regalloc_phi.c:550 scans the accum, this does not).
2. frame.c: tcc_ir_asm_frame_ref via lines 497-499.
3. 489-492 (irop_get_stack_offset, tccir_operand.c:2105).
4. tccir_operand.c:2107.
5. regalloc.c:1435 call placed after allocation (caller guarantee); 512 is the early call.
6. 504 and ra_reserved_frame_floor 462-471.
7. NOTHING (not examined: whether passes after 1435 add STACKOFF operands).

**Tried.**
- 1 (accum): out/a1.c, out/a2.c, out/b1.c: MLA accumulators stayed vregs (V0), never STACKOFF, so no slot was named only by the accum; same.
- 1/5: out/b1.c: 12-argument loop with many MLA and spilled values; same.
- 2: out/b2.c: ARM inline asm with "=m"/"m" operands on locals; same (498-499 ran; asm refs matter only in b2).
- 6: out/b1.c variadic, out/c1.c __builtin_apply_args and nested function with trampoline; same.

**Open.**  Weak: the function is small and the program lines ran (19-20 of 21), but no program got a slot referenced only by an MLA/FMA accumulator or only by a 64-bit-pair/struct STACKOFF, so condition 1 rests on the accum being a vreg after the passes that run before this scan (not proven; the sibling scan in regalloc_phi.c:550 includes it). Condition 7 not looked at. Did not read the earlier card.

## `setup_register_allocation`

- hash: 48634cd6c7
- status: draft
- report: frame-relayout-drops-array-named-by-its-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Before allocation it lowers `loc` to the lowest frame offset any IR operand (or inline asm SValue) names, then to the reserved floors (variadic area, apply-args, trampolines); caps `registers_for_allocator` at 12 if the function has an IJUMP or the level is below -O1; and, if the function has SETJMP/NL_SETJMP, marks every VAR vreg address-taken so it lives in memory.

**Needs.**
1. Every frame byte the function reads or writes lies at or above the final `loc` (nothing live below SP), including objects named only through a mid-object or end address.
2. Every STACKOFF operand in dest/src1/src2 is seen: the op's has_dest/has_src1/has_src2 flags are right and no op keeps a frame ref in an operand of another tag.
3. Frame refs that no IR operand carries (inline asm values, variadic save area, apply-args block, nested trampolines) are covered.
4. The register budget is lowered whenever an IJUMP exists, and the lowering holds for every function it must hold for (not leaked wrongly to or lost for later functions).
5. A setjmp function keeps in memory every value that a valid program reads after the second return (values not modified after setjmp survive in callee-saved registers restored by longjmp; modified ones are indeterminate by the C rules).
6. The SETJMP save area (hidden 32-byte slot) is inside the frame.

**Checked by.**
1. NOTHING for objects named only by an interior/end address (known: frame-relayout-drops-array-named-by-its-end.md); for others line 489-499 (operand offset minimum).
2. regalloc.c:482-484 reads all three operands through the op config; 487 tests the tag.
3. regalloc.c:497-499 (asm), 504 + 462-470 (reserved floors).
4. regalloc.c:516-525 and 527-528 (the cap is written to tcc_state and never restored per function: it leaks to later functions, which costs registers, not correctness).
5. regalloc.c:543-557 marks VAR only; PARAM and TEMP vregs are not marked. Judged not a bug: the only programs that need it read objects modified after setjmp, which the hosts disagree on (indeterminate).
6. regalloc.c:482-484: the area is a STACKOFF src2 of SETJMP, so it is seen by the scan.

**Tried.**
- a1.c, c1.c, c2.c: struct/array/char/long long/double locals, interior and end pointers, sret temps, followed by a stack-hungry call: same.
- a2.c: va_start/va_copy and VLA with a deep call: same.
- a4.c: computed goto with local array (IJUMP cap ran): same.
- a5.c, b2.c: GNU nested functions capturing locals, non-local goto: same (a5 first had a wrong expectation of mine, 69 is right).
- a6.c: libc setjmp/longjmp (does not emit SETJMP; lines 537-555 not run): same.
- a7.c: inline asm with memory operands on locals: same.
- b1.c: __builtin_setjmp/longjmp with unmodified locals, volatile counter, in a loop (marking loop ran, 26 of 30 lines): same.
- Param/var modified after __builtin_setjmp: the hosts disagree (clang -O2 differs), so the program is not valid; no verdict.

**Open.**  Weak: the function is 30 lines, 14 to 26 lines ran in every program; no new bug. Not run: x86_64. (Verification: the judge's line data shows b2.c, the nested function with a non-local goto, ran 537-538 and the marking loop 543-555 except 547 (the NOP skip), so the NL_SETJMP path ran there, with `same`.) The permanent lowering of registers_for_allocator across functions was not measured.

## `run_post_ra_optimizations`

- hash: e5aaa75e6c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Invokes bitfield-to-BFI, barrel-shift fusion, shift-pair-to-UBFX, and narrow-store optimizations when optimization level > 0.

**Needs.**
1. Each invoked optimization pass preserves program semantics for the IR it receives.

**Checked by.**
1. NOTHING — no guard in this function validates the safety of the passes it invokes.

**Tried.** All programs reached the function (10 of 10 lines, fully exercised); all verdicts "same". r1_8.c reached the bitfield fusion but did not produce an address-taken parameter modified between the bit operations.

**Open.** The bitfield fusion's address-taken-variable safety condition was not exercised (matches open report bfi-insert-reads-param-after-store-through-its-address.md).

## `run_ssa_and_post_ra_passes`

- hash: 2fbda9a4dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs SSA register allocation and then, at -O1 and up, the post-RA rewrites in order: stack-param promote (before), cmp_imm_swap, cmp_imm_adjust, backedge_phi_hoist, forward diamond, abort_tail_merge.

**Needs.**
1. Each pass runs only at optimize > 0 and only when not disabled by name.
2. The loop stack-param promotion runs before allocation, so the allocator sees its result.
3. The compare passes run after allocation, so constants that the SSA engine folded into a compare are swapped or adjusted.
4. The order is fixed: phi hoist, then diamond, then tail merge, with no NOP compaction between them.
5. Each callee leaves the IR valid for the next one (dump_after_pass runs the checker only for the swap/adjust, hoist and diamond stages).
6. The callees keep the meaning of the program (flag readers complete, copies NOP'd only when both sides hold the same register).

**Checked by.**
1. regalloc.c:588, 602, 604, 608, 613, 618 (each has the optimize test and the pass-name test).
2. regalloc.c:588-592 (the call is placed before tcc_ir_ssa_regalloc).
3. regalloc.c:592-605.
4. regalloc.c:608-619 (source order).
5. regalloc.c:606, 610, 615 (tcc_ir_dump_after_pass calls tcc_ir_check_pass). Nothing checks the IR after abort_tail_merge at 619; the caller's next step is the jump-thread loop.
6. NOTHING in this function; it is the callees' job. The diamond pass has an open report.

**Tried.**
6. out/a1.c, a2.c (cmp_imm_swap/adjust: constants at and next to encodable limits, signed and unsigned, constant on the left, SETIF and JUMPIF readers). out/a3.c (loop phi rotation, noreturn tails). out/a4.c, b1.c (pointer diamond in a loop, select shapes, switch, abort tails). All "same" with 24 of 24 lines of this function ran.

**Open.**  The function is a sequence of calls: the callees (cmp_imm_swap.c, backedge_phi_hoist.c, if_convert.c's post_ra_forward_diamond, abort_tail_merge.c) were not reviewed past cmp_imm_swap.c. Weak: the programs mostly reach the dispatch lines, not the callees' branches. In cis_collect_readers a flag reader at the target of a JUMPIF that follows the compare is not collected; I could not build IR where one exists. Nothing is known about abort_tail_merge and backedge_phi_hoist.

## `run_jump_threading_loop`

- hash: b049f8a59b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Iteratively runs jump threading, fallthrough elimination, jumpif inversion, and orphan-cmp elimination up to 3 rounds, breaking when DCE produces no changes.

**Needs.**
1. jumpif_invert does not delete or retarget a jump edge that is reachable from a label whose address is taken (IJUMP target).
2. The loop terminates (no infinite cycle between threading and DCE).

**Checked by.**
1. NOTHING.
2. L628 (outer loop bound 3) and L636–639 (DCE break) are the termination guards themselves; no external test verifies they suffice.

**Tried.** All programs reached the function (10 of 12 lines); the DCE-disabled break path (L638–639) was not exercised. r2_4.c had computed goto but did not produce the JUMPIF diamond needed for jumpif_invert. All verdicts "same".

**Open.** The jumpif_invert label-address safety condition was not exercised (matches open report jumpif-invert-ignores-label-address.md).

## `interval_holds_reg`

- hash: c997de136d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 when interval `c` occupies core register `reg` (via r0 or r1), 0 otherwise.

**Needs.** (none — trivial comparison on two fields)

**Checked by.** (none)

**Tried.** No program ran any line of this function ("did not run" in all verdicts). The calling code in run_register_coalescing never reached the inner loop.

**Open.** The function was never reached; no program produced the live-interval shape needed to enter the coalescing inner loop.

## `spill_slot_ref_index`

- hash: f481a99571
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the index in the VAR+TEMP+PARAM reference array for a given vreg, or -1 if the vreg is invalid or out of range.

**Needs.** (none — trivial arithmetic lookup on vreg encoding)

**Checked by.** (none)

**Tried.** All programs reached the function (9–11 of 13 lines). The VAR case (L791–792) was not exercised in most programs; the default case (L797–798) was not exercised. All verdicts "same".

**Open.** The default case (unknown vreg type) was never exercised.

## `spill_slot_weights`

- hash: cab73e2f7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns, per linear-scan interval, the number of static operand references (dest, src1, src2, MAC accumulator) to its vreg in the IR; the slot compactor uses it only to order spill slots (hottest nearest SP).

**Needs.**
1. refs[] is large enough for every VAR/TEMP/PARAM index (and out-of-range vregs are skipped, not written).
2. Every operand an instruction names is visited (dest, src1, src2, accum), so no slot is undercounted; NOP'd ops are skipped.
3. The ops[] buffer cannot overflow (max 4 operands).
4. weights[] is indexed by interval index and sized for all intervals, matching what tcc_ls_compact_stack_locations_weighted reads.
5. A wrong weight can only change slot order, never correctness: the consumer keeps shared slots shared, aligns by size, and breaks ties by index (no overflow: 64-bit products).

**Checked by.**
1. 806-807 sizes refs nv+nt+np+1; 784-799 spill_slot_ref_index range-checks every type and returns -1 otherwise (827 guarded by idx >= 0).
2. 815-822 use irop_config has_* flags and tcc_ir_op_is_mac; 811 skips NOP.
3. 813: ops[4] = dest+src1+src2+accum, the maximum.
4. 830 sizes next_interval_index+1; 831-835 index by i; tccls.c:211-235 reads weights[i] in the same index space.
5. tccls.c: slot_cold_first (175-178) uses uint64_t and an index tie-break; slots keyed by old offset (219-230) so sharing survives; alignment at 255.

**Tried.**  Nothing broke it. Three programs (many spilled int, long long, double, float, short and char locals and arrays; a loop of 12 chained MLA-shaped values) all gave "same" with 26/26 lines of the function run. Not tried: -Os vs -O2 packing near the 1020-byte [sp,#imm] limit, large frames, and STRD/LDRD adjacency after reordering (the consumer, not this function).

**Open.**  Whether the reorder by weight breaks any later pass that assumes slots stay in first-met order (the STRD/LDRD pair peepholes are said to test adjacency themselves; I did not read them). Whether every MAC op's accumulator is always at pool[base+3] when the op has fewer operands, or reads a stale pool entry (tcc_ir_op_get_accum has no has_* check); that would only skew a weight. Weak: the function is trivial and hardly bug-prone.

## `finalize_nested_functions`

- hash: 9b7755962c
- status: draft
- report: nested-captured-stack-composite-param-partly-copied.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  After register allocation, copies the allocated frame offsets of captured vregs into each nested function's captured_offsets, compiles the nested functions, and restores/decides frame-pointer and LR-save state (FP kept unless every nested function is inline-marked with no real calls and no trampoline, or the IR holds a SET_CHAIN / INIT_CHAIN_SLOT).

**Needs.**
1. A captured vreg's offset is copied only from the IR that owns it (not a parent's/sibling's IR).
2. A captured vreg that has a real allocation gets its final offset; one with offset 0 keeps the earlier value (meaningful only if 0 is never a valid slot).
3. A captured stack-passed parameter has a home the child can name (offset is not caller-area relative).
4. The frame pointer stays when any nested function needs a chain off R7 (trampoline, real call, not inline-marked).
5. A SET_CHAIN / INIT_CHAIN_SLOT in the parent's IR forces the frame pointer.
6. Flags changed by compiling the nested functions (force_fp, force_lr, need_fp) are restored to the parent's values where the parent does not need them.
7. func_ind / the symbol are set after the nested bodies, so the parent's text start is right.

**Checked by.**
1. 1163 (nested_capture_owned_by, tcc.h)
2. 1171-1173 (try_get NULL guard, offset != 0)
3. NOTHING (codegen.c comment 548-556 claims parameters stay in a register or are copied; a stack-passed composite is only partly copied)
4. 1181-1187
5. 1193-1195, 1201-1202
6. 1198-1200
7. 1204-1205

**Tried.**
3. e1.c/e5.c/d3.c/d4.c: a struct param beyond r0-r3 captured by a nested function: s.c reads wrong (o0). Known: nested-captured-stack-composite-param-partly-copied.md. b1.c, d1.c same cause. e3.c (s.a, first word), c1-c4, e4 (int stack params, also through two levels) pass.
1,2,4,5. a1-a4, b2-b4, g1-g4: sibling/child/grandchild captures, recursion, pointer-to-nested via trampoline, doubles/long long captures, alloca/VLA with inline nested, big-arg calls from recursive nested: all same.

**Open.**  Lines 1185-1186 (non-inline nested function with no sym type) were not reached by every program (g1/g2 at always_inline ran 32 of 34 lines). No -O1+ levels were checked for composite captures; the known report covers them. Condition 2's "offset 0 means unallocated" was not attacked separately.

## `ir_call_is_tail_positioned`

- hash: 313cc061ed
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when the call at `call_idx` is a real function call whose result (if any) is immediately returned (or discarded by `RETURNVOID`) with nothing but dead `NOP`s after it, so callers may convert the function to `tail_call_only`.

**Needs.**
1. Pseudo-calls that emit inline instructions (`__tcc_vfp_ret_*`, `tcc_is_inline_machine_call`) return 0.
2. No non-`NOP` instruction and no jump target (`is_jump_target`) sits between `call_idx` and the matching return instruction `j`, nor on any `NOP` after `j`.
3. `j` is `RETURNVOID` (after `FUNCCALLVOID` or `FUNCCALLVAL`), or `RETURNVALUE` whose `src1` vreg equals `call_dest`'s vreg (`>= 0`).
4. `ret_src` is a plain value read (`!ret_src.is_lval`, `!call_dest.is_lval`) of matching width, type, and signedness with `call_dest` (no unperformed truncation/extension/dereference).
5. Callers veto `tail_call_only` if the call returns a hard-float VFP value, uses stack args/frame/`sret`/SSP/static chain/`text_and_data_separation`/varargs/complex FP.

**Checked by.**
1. `regalloc.c:71-77`.
2. `regalloc.c:86` checks `!nq->is_jump_target` and `80-81, 114-120` skip `TCCIR_OP_NOP`; `NOTHING` checks `is_jump_target` on skipped `NOP`s between `call_idx` and `j` or after `j`.
3. `regalloc.c:88-108`.
4. `NOTHING` in `ir_call_is_tail_positioned` (frontend/lowering emits `LOAD`/`ZEXT`/`SEXT` before `RETURNVALUE`).
5. Callers `regalloc.c:441-447`, `regalloc.c:1366-1396`, and `codegen.c:4346, 4486, 4506, 7867`.

**Tried.**  `out/tail_1b.c`, `out/tail_1c.c`, `out/tail_1d.c`, `out/tail_1e.c`, `out/tail_1f.c` (`goto`/`goto *p`/`switch` to dead statement after call): C frontend does not emit `RETURNVOID`, and with `RETURNVALUE` a bypassed call requires a phi so `call_vr != ret_vr`. `out/tail_2.c` (`return *get_ptr(x)`), `out/tail_3c.c` (`return (unsigned char)get_wide(x)`), `out/tail_4.c` (`f_tail`, `f_trunc64`, 26 of 33 lines), `out/tail_5b.c` (`-minline-atomics`, `if/return`, 27 of 33 lines), `out/tail_6.c` (`// float-abi: hard`, 27 of 33 lines): all `same`.

**Open.**  If `TCCIR_OP_RETURNVOID` is ever emitted or introduced via TIR/IR optimization after a `NOP` with `is_jump_target == 1`, `ir_call_is_tail_positioned` will still return 1 and `codegen.c:7867` may omit the epilogue.

## `run_register_coalescing`

- hash: 9f898b8d72
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Swaps the physical register of one `VAR` having an `incoming_reg0` hint with an overlapping `blocker` holding `wanted_reg`, updating `LSLiveInterval`, `IRLiveInterval`, `dirty_registers`, and `live_regs_by_instruction`.

**Needs.**
1. Both `hint_li` and `blocker` live in registers (`stack_location == 0`, `0 <= r0 < PREG_NONE`, `r1 < 0`), do not cross calls, belong to the same register file (both GPR or both VFP), and neither is a split vreg with multiple `LSLiveInterval`s.
2. Neither `hint_li` nor `blocker` is `phi_pinned`, neither is a graph-coalesced `co_member` (whose erased copies require the class register), and `blocker` is not ABI-pinned (`PARAM` or `b_iri->incoming_reg0 >= 0`, e.g. `static_chain_vreg`).
3. No other interval `c` holds `have_reg` anywhere overlapping `[blocker->start, blocker->end]` (inclusive, including point intervals `start == end`) or holds `wanted_reg` anywhere overlapping `[hint_li->start, hint_li->end]`.
4. `ls.intervals` bounds and `live_regs_by_instruction` are still accurate after `ra:ssa_post_ra` and `ra:jump_thread`, and updating `live_regs_by_instruction` at `766` preserves bits of any third interval sharing `have_reg` or `wanted_reg` at an endpoint.

**Checked by.**
1. `regalloc.c:660, 684, 691, 699` check `r0 >= 0`, `r1 < 0`, `!crosses_call`, same register file; `NOTHING` checks `stack_location == 0`, `r0 < PREG_NONE`, or split vregs.
2. `regalloc.c:673, 704, 711` check `hint_iri->phi_pinned`, `b` not `PARAM`, `b_iri->phi_pinned`; `NOTHING` checks `hint_li->co_member`, `b->co_member`, or `b_iri->incoming_reg0 >= 0`.
3. `regalloc.c:729-739` checks `c != hint_li && c != blocker`, `NOTHING` for inclusive endpoints (`<`/`>` misses point intervals `start == end` and touching endpoints).
4. `NOTHING` for post-RA interval staleness after `ra:ssa_post_ra`/`ra:jump_thread`, and `NOTHING` for endpoint bit preservation at `766`.

**Tried.**  `out/coal_1.c` through `out/coal_10.c`: at `-O1`+ (`-O1`, `-O2`, `-Os`), `ssa_var_promotable` (`ssa.c:706, 711`) promotes every register-resident value-defined `VAR` to `TEMP`, so `663` skips them all; at `-O0`, only `FUNCCALLVAL` dests get `incoming_reg0 = 0` (`codegen.c:437`) and they already receive `r0` (`677` skips; 15 of 76 lines ran in `coal_5.c`).

**Open.**  If any `STORE`-only non-`addrtaken` `VAR` ever receives a register (`r0 >= 0`) and `incoming_reg0 >= 0` at `-O1`+, the missing `co_member`, `stack_location`, `incoming_reg0`, and `<=`/`>=` boundary checks can corrupt registers.

## `tcc_ir_backend_regalloc_pipeline`

- hash: 1f94332685
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Runs the backend register-allocation and post-allocation passes in order, preserving `tcc_state->registers_for_allocator` across the per-function allocator cap and finalizing stack layout and nested functions.

**Needs.**
1. `pop_local_syms` and `tcc_ir_mark_return_value_incoming_regs` precede `setup_register_allocation` and `tcc_ir_ssa_regalloc`.
2. `tcc_state->registers_for_allocator` capped by `setup_register_allocation` (`IJUMP` / `-O0`) is restored before nested functions or later functions run.
3. `run_jump_threading_loop` runs after `run_ssa_and_post_ra_passes` and before `tcc_ir_opt_redundant_cmp`.
4. `compute_min_stack_ref` and `run_register_coalescing` run before `compute_stack_layout`, which runs before `finalize_nested_functions` (so parent capture offsets are final).
5. `shift64_dead_half`, `zero_half64`, and `cmp_hi_only` run in order (`zero_half64` before `cmp_hi_only`) and no pass below them invalidates their single-use / dead-half / compare-half side-table annotations.

**Checked by.**
1. `regalloc.c:1407-1408, 1414, 1421`.
2. `regalloc.c:1410, 1437`.
3. `regalloc.c:1421, 1424, 1430-1431`.
4. `regalloc.c:1435, 1439, 1468, 1471`.
5. `regalloc.c:1450-1464` enforces order among the three annotation passes; `NOTHING` enforces the comment invariant (`1447, 1454, 1461`) that nothing below rewrites operands (`compute_stack_layout` at `1468` calls `tcc_ir_move_coalescing` -> `ra_copy_propagate`/`ra_retarget_producer`, and `run_post_alloc_passes` at `1482` calls `tcc_ir_opt_returnvalue_merge`).

**Tried.**  `out/pipeline_1.c` (exercising 64-bit `zero_half64`, `shift64_dead_half`, and `cmp_hi_only` with copies and conditional branches; 49 of 53 lines ran, only `do_bench` lines `1476-1479` skipped): `same` (`ra_copy_propagate` and `ra_retarget_producer` only propagate copies already counted before the annotations).

**Open.**  Nothing.
