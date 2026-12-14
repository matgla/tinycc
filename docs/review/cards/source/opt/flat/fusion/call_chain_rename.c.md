# source/opt/flat/fusion/call_chain_rename.c

## `tcc_ir_opt_call_chain_rename`

- hash: cc03e99737
- status: draft
- report: call-chain-rename-ignores-asm-goto-exit.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For `V = CALL f; PARAMVAL[0] V; ...; V = CALL/ASSIGN/LOAD` it replaces V by a fresh TEMP only in the first CALL's dest and in that PARAMVAL's src1 (is_lval cleared); every other def and use of V stays.

**Needs.**
1. CALL i is the only def that reaches PARAMVAL j: nothing but fallthrough gets from i to j (no join on j, none on a NOP between i and j), and j reads V as a plain value (not `*V`).
2. After the PARAMVAL and before the redefinition of V no instruction reads V in any operand slot: src1, src2, a store's address in dest, the 4th operand (MLA accumulator), an asm input.
3. No op other than a store has V as an lvalue dest (a write through V = a read of V) in that range.
4. No path leaves the range while V is live: JUMP, JUMPIF, IJUMP, SWITCH_TABLE, RETURN*, `asm goto`, longjmp-like ops.
5. No path enters the range in the middle (a jump target) before the redefinition.
6. The redefinition writes all of V with a non-lval dest and comes before any read.
7. The new TEMP has V's width and signedness (btype, is_unsigned), and the PARAMVAL src keeps what the backend needs of the old operand.

**Checked by.**
1. 67 (`next_q->is_jump_target`), 71 (same vreg), 76-78 (param 0); a NOP between i and j that is a jump target: NOTHING (62-63 skip NOPs without looking at the flag); the PARAMVAL src as `*V`: NOTHING (line 146 builds the new src with is_lval=0; the comment at 73-75 is a claim).
2. 99-101 (src1), 102-106 (src2), 108-113 (STORE* dest), 115; the 4th operand (MLA accum, SELECT cond, ...): NOTHING; asm input is an ASM_INPUT src1: 99-101.
3. NOTHING (a non-STORE op with lval dest, e.g. `ASM_OUTPUT V***DEREF***`, is neither a read nor a redef: 117-129 skip it).
4. 92-94 for JUMP, JUMPIF, IJUMP, RETURNVOID, RETURNVALUE, SWITCH_TABLE; `asm goto` (INLINE_ASM, IROP_A_MAY_BRANCH): NOTHING, BUG (call-chain-rename-ignores-asm-goto-exit.md); SETJMP, LONGJMP, NL_*, TRAP, BUILTIN_RETURN: NOTHING.
5. 88 (`kq->is_jump_target` before the NOP skip).
6. 117-123 (dest vreg == V, `!is_lval`, op FUNCCALLVAL, ASSIGN or LOAD; any other op ends the scan unsafe: 127, 131).
7. 140-141, 144-146 (btype and is_unsigned copied; other operand fields such as aux are not).

**Tried.**
- Condition 4, `asm goto` with a label that reads y, redefinition by LOAD or CALL: out/b1.c, out/b2.c `t_load`: hit (wrong value 100 / garbage for 107).
- Redefinition by ASSIGN (`y = z + 5`, an ADD): out/b2.c `t_assign`: same; the redef is an ADD, so the scan ends unsafe at 127.
- Condition 4, `goto *p` after the PARAMVAL, `switch` with `return y` in a case, setjmp between: out/i2.c: same, but the rename never fired (redef not reached: JUMP* end the scan) - proves nothing.
- Condition 7, call results of `long long`, `double`, `unsigned char`, `signed char`: out/f2.c: same, rename fired.
- Condition 2, y read by `ADD`, `ASSIGN z = y`, `*p = y`, asm input `"r"(y)`: out/a2.c, c1.c, i1.c: same (reads seen at 99-106), never renamed.
- Condition 2, MLA accumulator: out/a2.c, c1.c, m1.c: MUL+ADD is not an MLA yet at this pass (the fusion at -O2 did not take a call result as accumulator), so slot 4 was never exercised.
- Condition 3, `asm("str %1, %0" : "=m"(*p) ...)` after `p = f2(a); g2(p)`: out/h1.c: same; the frontend leaves `T0 <-- V0 ASSIGN` between, which line 99 sees as a read.
- Condition 1, PARAMVAL with `*V` (`g(*p)`, `g(*p)` with a struct): out/a4.c, e1.c, e2.c: same; an ASSIGN sits between CALL and PARAMVAL so the pattern never matched.
- Condition 1, join at the CALL or the PARAMVAL (`if (c) y = f(a); g(y);`, `c ? f(a) : z`): out/g1.c: same, pattern not matched (a JUMP follows the CALL).
- Other shapes: loop `y = f1(y); g1(y);`, `h(y, k(b))`, `h(y, f1(k1(b)))`, `h(y, y)`: out/a1.c, f1.c, i1.c: same, rename fired in a1.c and f1.c.

**Open.**
- Condition 1, NOP join between i and j: not reached. A NOP there must come from a pass in run_opt_pipeline before this one (gens_fusion, disp, chain, pair_reorder) and carry `is_jump_target`; I found no program that gets one.
- Condition 1, `*V` PARAMVAL and condition 3 (lval dest) and the 4th operand of condition 2: read in the code only; the IR they need never appeared here at this point of the pipeline. Whether another pass can produce `PARAMVAL V***DEREF***` right after the CALL is not known.
- The longjmp-like ops (4) are invalid-program territory in plain C (V modified after setjmp); `__builtin_longjmp` / nested non-local goto not tried (clang cannot compile nested functions).
- The rename's effect on regalloc (T in r0 while PARAMVAL[0] waits for later params) is not reviewed; only the IR-level conditions were.
- Whole function (130 lines) was read; no line range skipped.
