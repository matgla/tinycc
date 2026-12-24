# source/opt/flat/dce/noreturn_collapse.c

## `tcc_ir_opt_noreturn_collapse`

- hash: 267b7a8660
- status: draft
- report: noreturn-collapse-ignores-switch-table-exit.md, noreturn-collapse-publishes-noreturn-on-shared-function-type.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  At -O2/-Os, when a body has no return, call, asm, longjmp, volatile access or exit jump and ends in an unconditional backward JUMP, it replaces the whole body by one self-jump (`b .`), suppresses the epilogue (`ir->noreturn`), and, if the body had a store and the symbol is not weak, sets `func_noreturn` on the function's type Sym for callers.

**Needs.**
1. The pass runs only at -O2 or higher with DCE on (a function with a possible return is never collapsed).
2. The body has no RETURNVALUE/RETURNVOID.
3. No op in the body can call out, leave through another route, or has an effect the loop must keep: calls and call-sequence ops, inline asm, setjmp/longjmp, nl_setjmp/nl_longjmp, apply/return builtins, trap, VLA ops, IJUMP (computed goto).
4. No JUMP or JUMPIF leaves the function: no target at or past the last live op (NOP-skipping).
5. No entry and no default of a SWITCH_TABLE (or SWITCH_LOAD) leaves the function.
6. The function cannot fall off the end: the last live op is an unconditional JUMP.
7. That last JUMP goes back to an earlier live op (the loop is a real loop, the target is in range).
8. No volatile access (instruction flag, or volatile symbol on any operand) is dropped.
9. `func_noreturn` is published only for a function that really never returns, and only on a Sym that belongs to this function alone (not weak; not a type Sym shared with other function types).
10. The rewrite leaves a consistent function: all ops NOP, jump targets cleared, a self-jump at index 0, register/live info reset, `leaffunc` set, `noreturn` set so no `bx lr` follows.

**Checked by.**
1. regalloc.c: the caller (line 1238 `opt_dce`) and noreturn_collapse.c:39 (`optimize < 2`).
2. noreturn_collapse.c:56-57 (return in the bail list).
3. noreturn_collapse.c:59-85 (bail list), :84 IJUMP.
4. noreturn_collapse.c:163-173 with helper `nc_jump_exits` (lines 24-31); the final JUMP also at :158.
5. NOTHING. Lines 86-91 only set `has_jump`; the table targets are never read. New bug: noreturn-collapse-ignores-switch-table-exit.md.
6. noreturn_collapse.c:139-151.
7. noreturn_collapse.c:155-160.
8. noreturn_collapse.c:100-101 (access flag), :104-131 (volatile symbol); caller gives nothing more.
9. Weak: :187. Never-returns: follows from 2-7. Own Sym: NOTHING. Line 188 sets `type.ref->f`, which `__typeof__(&f)`, `__typeof__(f)` and `c ? f : g` share with other functions. New bug: noreturn-collapse-publishes-noreturn-on-shared-function-type.md.
10. noreturn_collapse.c:178-184 with `ir_opt_nop_body`, `ir_opt_set_self_jump0`, `ir_opt_reset_body_regs` (opt/util/block_scan.c:288-315); regalloc.c:1240-1241 sets `loc = 0`.

**Tried.**
- 5: out/s4.c (cases 0..4 fall through into `default: for(;;)`, `case 5:;` after the loop): hit, f becomes `b .` and main hangs. out/s6.c (same with `case 5: case 9:` and more cases): hit. out/s1.c, s2.c, s3.c (`break`/`return`/`goto out` in the cases): same, because the exits are JUMPs to n and are caught by line 171. out/s5.c (sparse values, compare chain, not a table): same.
- 9: out/t13b.c (`(c ? other : spin)();` in plain C) and out/t9.c, out/t4.c (`__typeof__(&spin) p = other; p();`): hit, a string literal after the call is not emitted. out/t13a.c (`c ? spin : other` with c selecting `other`), t5.c (no literal after the call), t6.c (typedef of typeof as parameter type), t7.c and t10.c (`__typeof__(spin) other;` declared and called directly), t8.c, t12.c (static table after the call), t13c.c (array of function pointers), t1.c, t3.c (typedef-declared prototype): same. t11.c (no store in `spin`): same, so the publication gate works.
- 1, 4, 6, 7: t2.c (switch with returns, no collapse), jump-only loops in t1-t13: the pass bailed out or collapsed correctly.
- 3, 8: not tried by program. An unobservable effect (volatile store or a call before an endless loop) cannot differ on the hosts, since the hosts must terminate; reading only.

**Open.**
- SWITCH_LOAD (a table that `switch_to_data` turned into a data load) was never reached: the sparse switch in s5.c became a compare chain. Condition 5 holds for it by the same reading, not by a program.
- `infinite_self_recursion.c:130` publishes `func_noreturn` on `type.ref` the same way; not judged separately.
- Whether a store removed before an endless loop is acceptable (an interrupt handler or another thread reading it) was not judged: the judge cannot see it.
- Why `__typeof__(spin) other; other();` (direct call, t7/t10) is not hit while the pointer forms are: not traced; presumably the sym's type is replaced by its own definition's type, or the call reads the Sym differently.
- Backend side of the collapsed function (prologue of a function with stack arguments, big frames, variadic functions) was not examined; `mov r4, r0` stays in front of the `b .` in s4 at -O2, harmless.

## `nc_jump_exits`

- hash: 5f3e15e130
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if jump target `jt`, after skipping `NOP`s, lands past the last live instruction `last_idx` (or `>= n`), meaning that edge can reach the epilogue.

**Needs.**
1. `jt >= 0` so `ir->compact_instructions[t]` does not index negatively.
2. `n == ir->next_instruction_index` and `last_idx` is the index of the last non-`NOP` instruction.
3. Caller applies `nc_jump_exits` to every control-flow target (including `SWITCH_TABLE` entries and `default_target`).

**Checked by.**
1. Caller `tcc_ir_opt_noreturn_collapse` (`noreturn_collapse.c:156, 169`) checks `jt < 0` before calling.
2. Caller `noreturn_collapse.c:35, 139-147`.
3. NOTHING in `nc_jump_exits`; caller `tcc_ir_opt_noreturn_collapse` omits `SWITCH_TABLE` / `SWITCH_LOAD` (covered by open report `noreturn-collapse-ignores-switch-table-exit.md`).

**Tried.**  `out/p09_trap_and_nc.c` (4/5 lines covered, `same`).

**Open.**  Nothing beyond `noreturn-collapse-ignores-switch-table-exit.md` in its caller.
