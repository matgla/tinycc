# source/opt/ssa/dce/ret_path_frame_store.c

## `dce_ret_path_frame_store`

- hash: b80ec41eac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  NOPs a STORE to a frame slot (a local, or a TEMP pointer that resolves to a stack location) when the straight-line code after it reaches a RETURN without a load, side effect, branch or impure read in between.

**Needs.**
1. The function has no static chain and no SET_CHAIN or INIT_CHAIN_SLOT (a nested function's "frame" store may be the parent's live frame).
2. The store really targets this function's frame: a local with vreg<0, or a TEMP pointer that resolves to a stack location, and not llocal.
3. Nothing between the store and the return reads the stored memory: no LOAD, LOAD_INDEXED, LOAD_POSTINC, BLOCK_COPY, SWITCH_LOAD, call, asm, and no lval source operand.
4. The return itself does not read the frame: RETURNVOID, or a RETURNVALUE whose source is a non-lval constant or TEMP.
5. Control cannot leave the straight line between the store and the return (no branch, and no join that matters).
6. The store is not volatile and does not touch a volatile variable.
7. A VAR or PARAM vreg read between the store and the return is not treated as pure (it shares storage with its home slot).
8. Memory that outlives the return is not removed (a store through a global pointer, an sret pointer, or the parent's frame).

**Checked by.**
1. ret_path_frame_store.c:40-46 (has_static_chain, SET_CHAIN and INIT_CHAIN_SLOT scan).
2. ret_path_frame_store.c:53-63. For the TEMP pointer case, ssa_opt_resolve_lea_stackloc at line 61 (not read in detail).
3. ret_path_frame_store.c:80-88, using ssa_opt_has_side_effects (rewrite.c:15), which excludes only MEM_READ, FLAGS_SET and FLAGS_READ. The reading ops are named at 80-82, lval sources are caught by dce_ret_op_is_pure_read at 84-85, and the MLA accumulator at 87.
4. ret_path_frame_store.c:72-79, using dce_ret_op_is_pure_read at line 77 (lval sources and VAR/PARAM vregs count as impure).
5. ret_path_frame_store.c:80, since the BRANCH hazard is in ssa_opt_has_side_effects. Not tested by a program: lines 80-83 broke out of the scan only on calls and loads in my programs.
6. ret_path_frame_store.c:90 (dce_instr_reads_volatile).
7. ret_path_frame_store.c:28-29.
8. ret_path_frame_store.c:53-63. Only frame destinations are accepted, so stores through a global or sret pointer are skipped.

**Tried.**
- e1.c, e2.c, e3.c, g2.c: an escaped local array or struct, a store after esc(a), then a return of a constant, an expression or a call result. Lines 91-92 ran in e1, e3, g2 (and g1), not in e2, so stores were NOPed there. All "same".
- f1.c: structs of 2, 3, 5 words, 2 chars and a double, plus long long and double locals, returned by value after the store. The NOP never fired there (the returns read memory), so the output stayed correct.
- g1.c: GNU nested functions that write the parent's local, called directly and through a pointer. The chain guard (lines 41 and 45) ran and the output was right.
- g1.c, e3.c: variable-index store, a loop of stores, a store with a volatile array, and a store through a volatile pointer. All "same".
- a1.c, a2.c, a3.c, b1.c, b2.c, b3.c: stores to unescaped locals. The SSA passes turned most of them into vregs before this pass saw a STORE, so the coverage is low (lines 52-92 partly unreached).
- c1.c, c2.c (and b1.c, same function k shape): the judge gave verdict irexec for function k at O1, pass compact_nops_pre_slfwd, "writes address 0x80000001". It happens with ssa:dce:ret_store disabled too and before this pass runs (lines 52-92 did not run in c1/c2; b1 gives the same irexec on the same k as c1). The compiled output was equal, so I did not report it.

**Open.**
- I did not find a miscompile; the 40-program budget was not used up (about 17 used).
- Lines 73-74 (the RETURNVOID branch) never ran. Every void function I wrote ended without an explicit RETURNVOID in the IR (the store was not removed there), so that branch is untested. Lines 85-88 and 59-62 (the TEMP-pointer path) ran in some programs but never fired a NOP. The program is weak there.
- ssa_opt_resolve_lea_stackloc was not read: whether it can resolve a pointer to a stack location with a variable index was not checked beyond f3 in g1.c.
- A flags writer or a select between the store and the return was not exercised with the NOP firing.

