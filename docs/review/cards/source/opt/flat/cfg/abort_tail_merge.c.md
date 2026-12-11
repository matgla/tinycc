# source/opt/flat/cfg/abort_tail_merge.c

## `tcc_ir_opt_abort_tail_merge`

- hash: fa3eaffe81
- status: draft
- report: abort-tail-merge-ignores-asm-goto-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For each noreturn zero-argument callee it keeps one `JUMPIF; call` site as a sink, inverts the other
sites' JUMPIF to branch to it, and NOPs their calls.

**Needs.**
1. The callee never returns.
2. Calls grouped by `Sym` do the same thing (same target, no arguments).
3. Nothing but the call is skipped: no other instruction between the JUMPIF and CONT.
4. Every entry into a removed call is redirected to the sink.
5. No jump lands inside the removed range past its first instruction.
6. The inverted condition is the exact complement, including unordered float compares.
7. The sink still holds its call when all rewrites are done.
8. The sink is known to later passes and codegen as a jump target.
9. The call behaves the same from the sink's place (registers, stack, static chain, state seen by the callee).

**Checked by.**
1. line 45 (`dce.c: tcc_ir_callee_is_noreturn`)
2. lines 47, 113, 142 compare only the `Sym`; the symbol operand's offset and dereference are NOTHING
3. lines 33, 40, 49
4. lines 95, 159-173 cover IJUMP, switch tables, JUMP, JUMPIF; `asm goto` is NOTHING (report). Line 159 trusts
   `is_jump_target`: NOTHING here
5. lines 52-54
6. line 154 (`cond_util.c: invert_condition`); that codegen's float conditions complement exactly is NOTHING here
7. line 151
8. line 200
9. NOTHING

**Tried.**
- 2: noreturn function pointers in an array and a struct (fnptr.c): missed, no site was accepted.
- 4: non-local goto from a nested function into a removed block (nlgoto.c): same.
- 6: float, double and long long guards with NaN (fpnan.c): same; the redirect loop did not run.
- 9, and 4/8 with `||`, switch cases, a loop, longjmp-ing callees (multi.c): same.

**Open.**  Staleness of `is_jump_target` after earlier passes was not audited. VLA/alloca frames, nested-function
callees (static chain), hard-float flags and out-of-range branches to a far sink were not tried. The MAX_SINKS
overflow path (lines 121, 148) did not run.

## `ir_abort_guard_site`

- hash: 7c509a1681
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns i+1 (the entry) and fills call index, condition, callee and cbz-eligibility when instruction i is a JUMPIF that skips exactly one argument-less noreturn call (after optional FUNCPARAMVOIDs) to j+1; otherwise -1.

**Needs.**
1. Instruction i is a conditional JUMPIF whose src1 imm is the condition and whose dest imm is the target index.
2. Only FUNCPARAMVOID lies between the JUMPIF and the call, and the call has argc 0, so nothing differs per edge.
3. The callee really never returns (declared noreturn, or the library's abort/exit/_Exit/quick_exit, not a user definition that returns).
4. The JUMPIF target is exactly j+1, so the guard is a clean diamond.
5. No jump enters the sequence after the entry (i+2..j).
6. Nothing other than the known jumps reaches the entry i+1 or the call: no `asm goto` label, no address-taken label (`goto *p`), no setjmp/switch-table re-entry.
7. The condition read from src1 is a real condition token that the caller can invert exactly.
8. The zero hint only picks the sink; a wrong hint costs size, not correctness.

**Checked by.**
1. line 26 (op test); the condition and target are read at 29-30 with no further check.
2. lines 33-34, 40-41, 47
3. lines 45 (tcc_ir_callee_is_noreturn: func_noreturn flag, or an undefined-or-library symbol named abort/exit/_Exit/quick_exit)
4. line 49
5. lines 52-54
6. Tree lines 74-75 (`ir_abort_seq_has_asm_goto_target`, added by 43a9e476d4 on 2026-12-10, after code.md was cut): a site whose i+1..j holds an `asm goto` target is kept inline; abort-tail-merge-ignores-asm-goto-entry.md is fixed and closed. The caller bails on IR_FN_IJUMP, SWITCH_TABLE and SWITCH_LOAD (abort_tail_merge.c:117). Entry i+1 is deliberately allowed to be a jump target, and the caller redirects only JUMP/JUMPIF predecessors. (Line numbers 26-54 above are code.md's; the tree's function starts at line 41.)
7. NOTHING here. The caller skips the site when invert_condition returns < 0 (abort_tail_merge.c:~160).
8. not needed for correctness

**Tried.**
- 6, 3, 7: I wrote four programs (out/a1.c to a4.c). a1 covers float NaN and integer guards with a longjmp noreturn, a2 covers `||`/`&&` guards that jump to the entry, a3 covers a label inside the guard and a loop, and a4 covers a user-defined returning `abort` defined after its use.
- Verifier re-judge (2026-12-11, claude-opus-5-5): a1, a2, a3 same (33-34 of 41 lines; not run: 55, 65-69, 73, 76, 84); a4 unclean (UBSan: a user `abort` that returns is UB, since <stdlib.h> declares it noreturn), so need 3's user-defined-abort case cannot be judged.

**Open.**
- Weak: three programs ran the function, all same; the asm-goto guard (74-75) ran only on its negative branch.
- Not judgeable / not fully tried:
  - a4: a user-defined `abort` that returns, defined after the guarded function. At that point the symbol is still UNDEF, so line 45 may call it noreturn. purity.c:93-99 says a defined library name still counts as the library's function, which looks deliberate.
  - a1 (float `<` guard with NaN) was judged same; invert_condition's exactness for every float condition was not read.
- Condition 6: the asm-goto guard was added after this review; no program here jumps into a site with `asm goto`.
