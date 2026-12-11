# source/opt/ssa/dce/unreachable.c

## `dce_unreachable`

- hash: 08075b72fd
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.** Walks the body's instructions from index 0 along JUMP/JUMPIF targets, every switch-table target and the fall-through, and NOPs each instruction the walk does not reach; returns how many it NOPed, and 0 for an empty body or one holding an IJUMP or an asm goto.

**Needs.**
1. Instruction 0 is where control enters the body, and `n` is the whole body.
2. Every successor of a reached instruction is reached: a JUMP's target, both edges of a JUMPIF, all targets and the default of a switch table, and i+1 for every op that falls through; RETURNVALUE, RETURNVOID and TRAP have none.
3. No reached instruction can leave for an index the walk does not name: no IJUMP, no asm goto, and no label whose address was taken that no IJUMP in this function names.
4. The five ops walked as terminators really never fall through, and every other op really does.
5. A call walked as a terminator really never returns.
6. The switch side table is current: the id is in range, `targets` is non-NULL for `num_entries`, and every target is still an instruction index.
7. NOPing an unreached instruction cannot break a reached one: nothing reached may name it, and no reached use may lose its def.
8. The bitmap and the worklist hold `n` instructions, each index is queued once, and marks outside [0, n) are dropped.

**Checked by.**
1. 21, 37.
2. 43, 45-48, 50-56, 59-62, 70-72.
3. 26-28 (IJUMP), 30-31 (asm goto); a label whose address was taken and that no IJUMP here names: NOTHING.
4. source/ir/op_props.c:105-142: the ops with IROP_A_NO_FALLTHROUGH are JUMP, IJUMP, SWITCH_TABLE, RETURNVOID, RETURNVALUE, TRAP, LONGJMP, NL_LONGJMP, BUILTIN_RETURN. The last three are walked as fall-through, which only keeps more code.
5. 66, through `tcc_ir_callee_is_noreturn` (source/opt/flat/dce/dce.c:24-37). **This does not hold**: see Tried.
6. 51 (id range). `targets` non-NULL: NOTHING (53-54 dereference it; frame.c:377 and switch_head.c:161 test it). The target indices are kept current by compact_nops.c:119-177, sra.c:1114-1121, switch_head.c:157-163, if_convert.c:978-985, bool_diamond_branch.c:312-324, loop_relayout.c:112-118, branch_thread.c:978-985, regalloc_phi.c:922-929, regalloc_entry.c:980-987.
7. 78-84, through `ssa_opt_nop_instr` (source/opt/ssa/engine/rewrite.c:22-53), which drops the instruction's use edges and leaves `def_instr`, `def_total` and every phi operand.
8. 33-35, 78; source/opt/util/block_scan.c:240-247.

**Tried.**
- Condition 5 breaks. `out/b29_noinline.c`, `out/b2_asmabort.c`, `out/b14_quickexit.c`, `out/b1_asmexit.c`: a function of this translation unit whose symbol name (here through `__asm__("abort")`, `__asm__("quick_exit")`, `__asm__("exit")`) is one of the four names in the list, defined after its caller, and returning. Judged `o0`: b29 host `4\n3\n` rc 0, tcc -O0 `1\n1\n` rc 0; b14 host `4\n3\n`, tcc -O0 `3\n3\n`; b2 host `4\n3\n`, tcc -O0 `1\n1\n`; b1 host `4\n3\n` rc 0, tcc -O0 `3\n3\n` rc 1. The IR shows the whole tail after the call NOPed between `ssa_phi` and `ssa:rmw_byte_clear` (out/b2.dump), and `ssa_phi`'s CFG already lists that block with `preds: -`, because source/ir/cfg.c:52-58 trusts the same predicate. It is -O0 only: with `noinline` on the callee the tail still stands in the final IR at -O1, -O2 and -Os (out/b29_O1.dump, out/b29_O2.dump, out/b29_Os.dump); without it the callee is inlined at -O1 and up. Report: noreturn-name-match-static-defined-later.md (the judge says `o0`). Missing condition: the name list may only answer for a symbol that is not defined in this translation unit at all, not for one whose definition simply comes later. Likely fix: in dce.c:31-36 treat a callee whose Sym belongs to this TU (or whose ElfSym is not yet created) as defined, or ask `tcc_state->nb_...`/the sym's own definition flag instead of `elfsym()`. Fix complexity: S.
- `out/b6_exit_before.c` (same program, callee defined before the caller): output correct at every level, which pins the cause to the callee being still undefined when the caller is optimised.
- `out/b24_plainexit.c`: the same program with a plain `exit` and no asm label is `unclean` (UBSan: "execution reached an unreachable program point"), so the hosts drop that tail too; the asm-label form is what isolates tcc's own decision.
- Condition 3, the label-address part: `out/b11_labeladdr.c` is `rejected` (clang: "indirect goto in function with no address-of-label expressions") and `out/b18_labeladdr2.c` is `unclean` (ASan rc 1). A label address that leaves its function is not a program the hosts accept, so this is unproven both ways.
- Condition 6, `targets` non-NULL: no program; frontend/gen/stmt/switch.c:139-174 always allocates it and no pass clears it.
- Condition 7: `out/b16_vrpdead.c` (arms VRP proves dead, whose defs feed a phi at a join and a phi inside a loop), `out/b22_irreducible.c` (loop with a dead second entry), `out/b17_deadswitch.c`, `out/b19_stress.c`, `out/b21_deadvla.c`, `out/b23_deadstores.c` (dead arms holding a switch dispatch, a VLA, a struct copy, inline asm, stores through a pointer and to an array, a printf): all `same`.
- Condition 2: `out/b3_cov.c`, `out/b5_cov.c`, `out/b15_all.c`, `out/b19_stress.c`, `out/b20_switches.c` (two live tables, one with min_val != 0), `out/b28_final.c`: all `same`. `out/b25_asmgoto.c` and `out/b26_ijump.c` are `same` with the label blocks reachable only by the asm goto / the `goto *` still in place, so both bails hold.
- Coverage: `out/b28_final.c` and `out/b19_stress.c` run 51 of 54 lines; 26-28 run in b26, 30-31 in b25, 42-57 and 63-69 and 80-83 across b19/b20/b28. Only 23 never runs.

**Open.**
- Condition 5 is broken, see the report. The same wrong answer also reaches source/ir/cfg.c:52-58 and source/opt/flat/dce/dce.c:127, so at -O0 the CFG loses the edge too.
- Why the deletion stops at -O1 is not established: the tail survives there, so `tcc_ir_callee_is_noreturn` answers 0 at every -O1 point, but I did not find what makes `elfsym()` differ.
- Line 23 (`n == 0`) never ran, even for `void e0(void) { }` in `out/b27_empty.c`.
- `ir->func_has_asm_goto` is set in source/ir/gen/asm.c:58 and is not among the fields the per-function reset in source/ir/gen/state.c:111-114 clears (it clears `func_has_label_addr`); if the state is reused the flag outlives the function, which only makes the pass bail more.
- Not looked at: the other sub-passes of source/opt/ssa/dce/dce.c:24-60, and whether the flat sweep in source/opt/flat/dce/dce.c removes the same code at -O1 and up (it shares the helper).
- 2026-12-04 (Claude Opus 5.5): `noreturn-name-match-static-defined-later.md` closed: fixed by cece2109f6; its test bug_libc_name_own_function.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.
