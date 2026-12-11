# source/opt/flat/dce/dce.c

## `tcc_ir_opt_dce__timed`

- hash: 8c7af6e3cc
- status: draft
- report: noreturn-attribute-written-on-shared-function-type.md, noreturn-collapse-publishes-noreturn-on-shared-function-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  NOPs every instruction not reachable from instruction 0 and returns how many it changed; does nothing in functions with IJUMP or asm goto.

**Needs.**
1. Every explicit jump target (JUMP, JUMPIF, switch entries and default) is followed.
2. Every op that can continue to the next one keeps i+1.
3. Labels entered only by computed goto are not removed.
4. asm goto targets are not removed.
5. Non-local goto labels and setjmp second returns have an edge in the IR.
6. A call ends the path only if the function actually called never returns.
7. A name taken to mean a noreturn library function really is that function.
8. NOPing label or switch targets in dead code leaves no live reference to them.

**Checked by.**
1. dce.c:85, 89, 99-102
2. dce.c:90, 136 (default); SWITCH_LOAD and LONGJMP take the default, which only keeps more.
3. dce.c:64 (relies on the IR_FN_IJUMP feature being current; fn_features_scan not read)
4. dce.c:67
5. frontend/gen/decl/decl.c:2914 onward: NL_SETJMP is followed by a JUMPIF to the label; setjmp continues at i+1 (dce.c:136).
6. dce.c:129 trusts `type.ref->f.func_noreturn`, a type Sym that may be shared: BROKEN (both reports above).
7. dce.c:34 (static, inline, defined here excluded)
8. NOTHING

**Tried.**
- 8: sw.c (dense switch with dead and fallthrough cases), cg in ag.c (static label table): same. Label address with no goto* was not tried.
- 1, 2: sw.c switch, setjmp loop: same.
- 4: ag.c asm goto: same.
- 6: cc.c (`c ? die : work`): same. fp.c (noreturn on a `__typeof__` function pointer): same. td.c, to.c, nr.c: o0.
- 7: sw.c static `exit` that returns: same.
- 5: nl.c rejected (clang has no nested functions), so only read, not run.

**Open.**  Non-local goto was not run. The weak-function guard in the inferred-noreturn writers needs two translation units and was not run. Attribute merges at decl.c:2709 and 3047 were not tested. fn_features_scan was not read.

## `tcc_ir_callee_is_noreturn`

- hash: bf1c497622
- status: draft
- report: noreturn-attribute-written-on-shared-function-type.md, noreturn-collapse-publishes-noreturn-on-shared-function-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if a call to `callee` never returns: its function type is marked noreturn, or it is an undefined, non-static, non-`__`-prefixed symbol named abort/exit/_Exit/quick_exit (by asm label if any).

**Needs.**
1. A NULL callee (indirect call) is not noreturn.
2. The type's func_noreturn flag belongs to this function alone (not a shared type Sym).
3. A function pointer, parameter, local or member that merely has such a name is not taken for the library function.
4. A static or inline function of this unit named like a library function is not taken for it.
5. A function of this unit that defines the name with external linkage is not taken for the library one (except by C11 7.1.3, reserved names).
6. The name checked is the symbol's real (asm) name, not the C identifier.
7. elfsym() is only used on symbols with a valid symtab index.

**Checked by.**
1. dce.c:26
2. NOTHING (known reports: shared function type)
3. dce.c:34 via purity.c:86-91 (locals/params are not external function syms; a1.c, a2.c same)
4. purity.c:86
5. dce.c:34 (esym defined) and purity.c:99 for `__` names; reserved names deliberately trusted
6. dce.c:37
7. elfsym.c:29 (s->c <= 0 guard); locals with positive s->c never reach it in tried programs

**Tried.**
- a1.c function pointer parameter named exit: same
- a2.c local and static-local pointers named exit/_Exit, struct member abort: same
- a3.c asm label "exit" on myexit and "abort2" on a returning function: same
- b1.c function with asm label quick_exit defined later in the unit: same (name check by identifier, conservative)
- b3.c plain exit() in a branch: same

**Open.**  Weak: only 4 judged programs ran the interesting lines. Callers' uses (loop_rotate, abort_tail_merge, etc.) not reviewed. Semantics of user-defined libc-named external functions left to the C11 reserved-name rule. b2.c rejected (asm label after first use, by design).

## `tcc_ir_opt_dce`

- hash: d5692a1b99
- status: draft
- report: noreturn-attribute-written-on-shared-function-type.md, noreturn-collapse-ignores-switch-table-exit.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Marks every instruction not reachable from instruction 0 by jump, jumpif, switch-table, fall-through and non-noreturn-call edges as NOP, and returns how many live instructions it killed.

**Needs.**
1. Every way control leaves an instruction is an edge in the walk (JUMP/JUMPIF target, SWITCH_TABLE entries and default, fall-through).
2. Targets reached by means other than those edges (IJUMP, asm goto, non-local goto labels, setjmp/longjmp returns) keep their code.
3. SWITCH_LOAD, SETJMP, LONGJMP, NL_*, BUILTIN_RETURN need no edge of their own (fall-through is conservative or the target is separately reachable).
4. A callee treated as noreturn really never returns (attribute, inferred flag, or library abort/exit name).
5. The table_id of a SWITCH_TABLE is valid and the target indices are instruction indices of the current array (no stale indices after compaction).
6. Already-NOP instructions are not counted as changes (fixpoint termination).
7. Indices out of range are ignored (idx<0, idx>=n), so a jump past the last instruction is not a crash.

**Checked by.**
1. dce.c: tcc_ir_opt_dce__timed lines 83-91, 99-102, 136
2. dce.c lines 64-68 (IJUMP, asm goto skip the pass); non-local goto: NOTHING that I could name, but nl1.c/nl4.c survive
3. dce.c line 114 (IJUMP fall-through, unreachable since line 64), default case 136 for the others
4. dce.c line 129 -> ir_opt tcc_ir_callee_is_noreturn lines 28, 34 (func_noreturn on type.ref: open reports above show it can be wrong)
5. dce.c line 96; the targets: NOTHING in this function (callers keep the table in step)
6. dce.c lines 150-151
7. block_scan.c ir_opt_reach_mark line 272

**Tried.**
- nl1.c, nl4.c: non-local goto from a nested function into labels that follow a return: same
- nl2.c: call to a user noreturn-looking helper and to exit() after if: same
- nl3.c, sw2.c: dense switch with returns, breaks, a loop inside a case, goto out: same
- sj1.c: setjmp/longjmp with code after the setjmp-taken branch: same

**Open.**  The code hardly ran beyond its 3 lines per program; the function is small and its correctness rests on the other passes (noreturn inference, switch table indices, label tracking). Not tried: SWITCH_LOAD edges, __builtin_apply/return, user definitions of a library name like exit, indirect calls through a noreturn function-pointer type.
