# source/opt/ssa/dce/orphan_params.c

## `dce_orphan_params`

- hash: 5a5978f51a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** NOPs every FUNCPARAMVAL/FUNCPARAMVOID whose call id belongs to no FUNCCALLVAL/FUNCCALLVOID left in the function, and returns how many it removed.

**Needs.**
1. Only FUNCCALLVAL/FUNCCALLVOID consume a FUNCPARAM; no other op binds arguments by call id.
2. A param and its call carry the same call id, read from the same operand slot with the same decoding.
3. Every live call is seen when has_call is filled (whole function, any distance or order from its params).
4. The bitmap holds every id that is indexed, and starts at zero.
5. A call missing from the IR is really never executed, or whoever removed it meant its arguments to go with it.
6. Dropping the param loses no side effect of its operand (volatile or faulting read).
7. Use lists stay consistent, so that the defs of the argument temps can die and live ones do not.
8. NOPing a quad that may be a jump target is harmless.
9. Ids shared by several calls (copied code, 16-bit wrap) never remove a live call's param.
10. Leaving an orphan behind (early return when max_cid is 0, i.e. only call id 0) is harmless.

**Checked by.**
1. NOTHING in this function. Read: the FUNCPARAM emitters listed by grep belong to calls (not each one opened).
2. orphan_params.c:29, 42, 52; tccir.h: TCCIR_ENCODE_PARAM / TCCIR_ENCODE_CALL.
3. orphan_params.c:38-45 (every instruction, no block or window limit).
4. orphan_params.c:30-31, 36-37, 43, 53.
5. NOTHING here; relies on the removers (dce_unreachable, ir_opt_nop_call_params users).
6. NOTHING.
7. rewrite.c: ssa_opt_nop_instr; dce.c: ssa_opt_dce rebuilds use lists when changes != 0.
8. rewrite.c: ssa_opt_nop_instr (the quad stays in place as NOP).
9. orphan_params.c:53-54 (any call with the id keeps all its params).
10. NOTHING.

**Tried.** (none judged a hit; removal lines 55-56 ran only in i.c, j.c, k.c, l.c)
- 1, 5: dead pure/library calls, strlen/memcpy/popcount, constant-false calls (a.c, c.c, f.c): same, nothing removed here.
- 5: noreturn die/trap/longjmp in a later argument, folded early (g.c, h.c, f.c): same, nothing removed here (also with TCC_DISABLE_PASS=dce).
- 5, 7: noreturn arm chosen by a constant only a later pass finds, so the earlier PARAMs are orphaned (i.c, j.c): same.
- 5, 7: same with struct, 64-bit and double arguments and temps shared with a later call (k.c): same.
- 5: same with longjmp and setjmp re-entry (l.c): same.
- 10: single dead call with id 0 (c.c `only`): same.

**Open.**
- 6: not attacked. A volatile read is not visible in output. On the unreachable-call path the argument order is unspecified, so dropping it is allowed there; for removed pure calls it is the remover's question (ir_opt_nop_call_params, dse.c), not reviewed.
- 1: the emitters of FUNCPARAMVAL were not each checked for a following call.
- 10: that the backend ignores a leftover orphan was not read in the code.
