# source/frontend/gen/value/vstack.c

## `vcheck_cmp`

- hash: 83f4c4060d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Materialises a pending VT_CMP/VT_JMP on vtop (via tcc_ir_codegen_cmp_jmp_set) before the stack is changed, unless code is really suppressed.

**Needs.**  1. vtop is a valid entry (vtop >= vstack).
2. A pending compare is turned into a value only when real code is wanted (not under nocode_wanted other than CODE_OFF_BIT).
3. The callee only touches the top entry.

**Checked by.**  1. line 49 `vtop >= vstack`.
2. line 49 nocode_wanted mask.
3. source/ir/codegen.c: tcc_ir_codegen_cmp_jmp_set (not read beyond its name).

**Tried.**  p1/p2/p3 judged `same`: compares and && / || chains in comma operands, for init/increment, discarded calls, ternaries, compare as first operand pushed under vswap.

**Open.**  The body of tcc_ir_codegen_cmp_jmp_set was not read; a VT_CMP lower than vtop is assumed never to exist.

## `vsetc`

- hash: 9c1fddaf5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Pushes a fresh SValue of the given type, register class and constant, after materialising a pending compare and resetting every per-value field.

**Needs.**  1. Room on the stack.
2. A pending VT_CMP on vtop is converted before the push.
3. Every field of the reused slot is reset (vr, pr0/pr1, spilled, underaligned, volatile_access, sso_reversed, packed_addr, sym).
4. cmp_op/jtrue/jfalse (union with c) are only read when r == VT_CMP.

**Checked by.**  1. line 60.
2. line 63.
3. lines 69-80.
4. NOTHING (comment line 81: callers that set r = VT_CMP set the fields themselves).

**Tried.**  p1-p3: same. Reuse of slots after discards of volatile, compare and bit-int values, no stale flag seen.

**Open.**  Fields added to SValue elsewhere that are not reset here were not enumerated against the struct.

## `vswap`

- hash: d0c9f6722d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Swaps the two top entries after materialising a pending compare.

**Needs.**  1. At least two entries.
2. A VT_CMP/VT_JMP on top becomes a value first (flags cannot survive the swap).

**Checked by.**  1. callers (all push two values first).
2. line 88 vcheck_cmp.

**Tried.**  Trivially: p1 (compare operand swapped by unary minus / gen_op), same.

**Open.**  nothing

## `vpop`

- hash: 7ff25a1e14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Drops vtop, first patching the pending true/false chains of a VT_CMP or the chain of a VT_JMP/VT_JMPI to the current IR position.

**Needs.**  1. A discarded compare's jump chains land at the next instruction.
2. A discarded VT_JMP/VT_JMPI chain lands here (only when there is an IR and chain >= 0).
3. Non-chain values are just dropped.
4. vtop is valid.

**Checked by.**  1. lines 111-114 (-1 sentinel).
2. lines 116-120.
3. by the else-less structure.
4. NOTHING (callers).

**Tried.**  p1/p2/p3: discarded `a && f(b)`, `a || f(c)`, `a && (f(1),1)`, ternary, for-init: same at all levels; line 120 ran in p3.

**Open.**  Chains held by a VT_JMP not on top were not tried; i386 branch is not compiled.

## `gv_discarded_volatile`

- hash: 5f86000cbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Loads a discarded volatile scalar lvalue into a register so the mandated read happens.

**Needs.**  1. Only when code is wanted.
2. Only lvalues of scalar (non-struct/void/array/VLA) type.
3. Volatile detected by type, volatile_access or the symbol's type.
4. gv is the right class for the type.

**Checked by.**  1. line 134.
2. lines 136-140.
3. lines 141-143.
4. RC_TYPE(type) line 144.

**Tried.**  p2/p3 judged same (volatile reads cannot be seen in the output, only the results are compared); volatile struct member `w->m`, global volatile, pointer-to-volatile read in comma/for/for-increment.

**Open.**  The number of reads (the point of the function) is not observable through the judge; the IR was not dumped. A volatile struct, `volatile int a[2]` element via an array and bit-field volatile were not tried.

## `vpop_discarded`

- hash: 6d9b121616
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops a discarded value: runs discard attribute/yasc checks, reads it if volatile, drops the return register of a just-emitted call, then vpop.

**Needs.**  1. Checks run before the value is lost.
2. Volatile read happens before the pop.
3. The call's return is dropped only if the last instruction is the call whose result is vtop->vr.
4. A VT_CMP/VT_JMP vtop is not treated as a call result.

**Checked by.**  1. lines 152-154.
2. line 155.
3. codegen.c: tcc_ir_codegen_drop_return_of (vr compare, vr >= 0).
4. line 156 (r is neither LVAL nor CONST; a VT_CMP has vr -1 from vsetc).

**Tried.**  p1: discarded calls returning int, long long, double, struct, mixed with compare operands, same at all levels.

**Open.**  A VT_CMP or VT_JMP value with a stale vr >= 0 (vset sets vr -1, but vseti(VT_JMP, ...) after vpushv-copied entries?) was not hunted.

## `vpush`

- hash: e5092192f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a constant 0 of the given type.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  p4.c (`sizeof(struct S)`, a TOK_SOTYPE operand, unary.c:316): 3 of 3 lines, same (verification, claude-opus-5-5).

**Open.**  nothing

## `vpush64`

- hash: 2630ba8b01
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a 64-bit constant of the given type with no ref.

**Needs.**  none beyond the types (ty is a complete type word)

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `vpushi`

- hash: f3ae95ca7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes an int constant (sign-extended).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `vpushi_of`

- hash: adc7c5cda8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes the constant v in the operand's own type if it is a bit-precise integer, else as an int.

**Needs.**  1. For a _BitInt type the value is wrapped/sign-extended to its width.
2. For any other type the int constant promotes correctly through gen_op (v fits int).

**Checked by.**  1. line 192 bitint_value.
2. callers pass -1/0/+1 only.

**Tried.**  p2: `_BitInt(7)` ++/--/-/~ and `unsigned _BitInt(5)` --/-/++ : same at all levels.

**Open.**  A 64-bit non-bit-int operand is pushed as int, relying on gen_op's promotion; correct for 0/±1.

## `vpushs`

- hash: 0930dab480
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a pointer-sized constant.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `vpushll`

- hash: cb555eabdb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a long long constant.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Callers (alloc.c:624 huge_local_to_vla, unary.c:976 member offset) are under `#if PTR_SIZE == 8`: the ARM judge never runs it. p4.c built with the instrumented x86_64-tcc (R.tcc_run_x86, -O0): struct member access ran lines 204-207, output `48 64`, right for x86_64 (verification, claude-opus-5-5).

**Open.**  nothing

## `vset`

- hash: ea12b29a6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a value with r and an int constant v.

**Needs.**  none beyond the types (v is an int: callers with 64-bit offsets use vsetc)

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `vseti`

- hash: 8f8e1e2b37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes an int-typed value with r and v.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `vpushv`

- hash: d610f20fdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Pushes a copy of an SValue.

**Needs.**  1. Room on the stack.
2. A pending compare below is not disturbed: no vcheck_cmp is called, so the caller must have no VT_CMP on vtop.

**Checked by.**  1. line 226.
2. NOTHING (callers push saved values; simd.c, call.c push stored entries).

**Tried.**  p1-p3 exercised vpushv only via ordinary paths: same.

**Open.**  A vpushv while a VT_CMP is on vtop (e.g. a builtin that duplicates a comparison result) was not tried.

## `vdup`

- hash: 5f71165e7f
- status: draft
- report: abs-builtin-volatile-operand-read-twice.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a copy of vtop (same SValue, same vreg) on the vstack.

**Needs.**
1. vtop is not VT_CMP/VT_JMP (the copy would share the jump chains).
2. The caller has not left a side effect pending in vtop (an lvalue copied is loaded twice).
3. Stack has room (vpushv).

**Checked by.**
1. NOTHING in vdup; callers: string.c abs path and misc.c self_rel_rvalue push plain values/lvalues.
2. NOTHING; the volatile double read is the open report abs-builtin-volatile-operand-read-twice.md.
3. vpushv line 226.

**Tried.**  abs of comparison results, bitfields, && / || results (a.c): same.

**Open.**  Callers outside string.c/misc.c not read.

## `vrotb`

- hash: 464a20ed2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rotates the element n-1 below the top to the top.

**Needs.**
1. n-1 <= vtop-vstack (enough elements).
2. VT_CMP in vtop is flushed first.

**Checked by.**
1. NOTHING (callers' contract).
2. line 244 vcheck_cmp.

**Tried.**  Exercised by b.c (6 of 7 lines).

**Open.**  Under nocode_wanted vcheck_cmp does nothing; not explored.

## `vrott`

- hash: 8ed82ad087
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rotates the top element down into position n-1.

**Needs.**
1. Enough elements on the stack.
2. VT_CMP flushed first.

**Checked by.**
1. NOTHING (callers' contract).
2. line 256.

**Tried.**  a.c (abs path uses vrott(3)): same.

**Open.**  As vrotb.

## `vrev`

- hash: 9729715c5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Reverses the top n stack elements.

**Needs.**
1. n <= stack depth.
2. VT_CMP flushed.
3. Loop swaps floor(n/2) pairs.

**Checked by.**
1. NOTHING.
2. line 267.
3. line 268 (checked by hand for n=2,3,4).

**Tried.**  Not run by any program: grep -w vrev finds only its definition (vstack.c:263) and the prototype; no caller in the tree, unreachable.

**Open.**  unreachable: no caller in source/ (rework 2026-12-10, claude-opus-5-5: `grep -rnw vrev source` finds only the definition vstack.c:263 and the tcc.h:4546 prototype, no address taken); dead code.

## `vset_VT_CMP`

- hash: 498a25fe95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Marks vtop as a flags result with op and empty jump chains.

**Needs.**
1. Flags really hold the comparison of vtop's operands.
2. vtop->c not needed (union with jtrue/jfalse).

**Checked by.**
1,2. Callers (generators) guarantee.

**Tried.**  out/c.c (`a < b && &gv`, `a < b || &sv`, `!(a == b) && &sv`) compiles a real compare instead: same, line 321 did not run. Rework 2026-12-10 (claude-opus-5-5): gen_op(TOK_NE) folds only a plain constant (int.c:84-85 c1/c2), and inside a function a constant last operand of `&&`/`||` takes cond.c:99 instead of gvtst_set (cond.c:135), so line 321 runs only with tcc_state->ir NULL, i.e. a file-scope initializer whose earlier operand is not constant: out/rw1.c (`// diag:`, `int g = &w && 1;` with a weak w) runs it, 6 of 6 lines of vset_VT_CMP, 9 of 9 of gvtst_set, and gets the expected "initializer element is not constant" (gcc gives the same error): same. Need 1 does not hold on this path (a synthetic VT_CMP with no compare, the hazard cond.c:104 describes), but with no IR nothing reads the flags and the initializer is refused.

**Open.**  A valid program cannot reach it: a file-scope initializer that gets here is always refused, and inside a function cond.c:99 takes every constant last operand.

## `vset_VT_JMP`

- hash: 1d64bb80c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts a VT_CMP vtop to a VT_JMP value with a test-jump chain.

**Needs.**
1. Chain start must be -1 not 0 (line 299).
2. Signedness flags of the original type are kept (line 301).
3. op<2 inversion is valid only for TOK_ULT/UGE style codes 0/1.

**Checked by.**
1. line 299.
2. line 301.
3. NOTHING beyond the 'small optimization' comment.

**Tried.**  out/c.c: same, 3 of 9 lines ran (the early return at 287-288). Both callers (load.c:624, 666) first materialise a VT_CMP/VT_JMP/VT_JMPI vtop through tcc_ir_codegen_cmp_jmp_set and return, so vtop is never VT_CMP here and lines 290-301 are unreachable.

**Open.**  Whether the jtrue/jfalse chains of the VT_CMP are consumed by codegen_test_gen is not checked here.

## `gvtst_set`

- hash: 394d23a90b
- status: draft
- report: float-truth-test-negative-zero.md, complex-condition-test-gen-real-part-only.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Makes vtop a comparison and appends chain t to its true or false chain.

**Needs.**
1. vtop non-CMP becomes CMP via != 0, else it is constant-folded (line 320).
2. gjmp_append chain index valid.

**Checked by.**
1. lines 316-321.
2. gjmp_append line 99.

**Tried.**  b.c: !( && ||) conditions.

**Open.**  Line 321 (constant) not reached.

## `gen_test_zero`

- hash: ab9494ea36
- status: draft
- report: float-truth-test-negative-zero.md, complex-condition-test-gen-real-part-only.md, complex-to-bool-cast-tests-real-part-only.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Makes vtop a test of zero/nonzero (op EQ inverts a CMP, otherwise compares with 0).

**Needs.**
1. For VT_CMP, EQ swaps both chains and flips op bit 0.
2. Operand is a scalar testable with != 0 (float -0.0, complex).

**Checked by.**
1. lines 338-343.
2. NOTHING; open reports.

**Tried.**  b.c all 10 lines.

**Open.**  none

## `check_nonvoid_value`

- hash: 1dc9f6901c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Errors if vtop has void type.

**Needs.**
none beyond the types

**Checked by.**
line 355.

**Tried.**  nothing

**Open.**  nothing

## `vpushsym`

- hash: f21c935127
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a constant symbol reference of the given type, offset 0.

**Needs.**
none beyond the types

**Checked by.**
trivial

**Tried.**  nothing

**Open.**  nothing

## `get_sym_ref`

- hash: 59402b6b49
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Creates an anonymous static symbol for a section offset and defines it in ELF.

**Needs.**
1. sec may be NULL (UNDEF).
2. Skipped under check_only.

**Checked by.**
1. line 386.
2. line 385.

**Tried.**  b.c/a.c: run.

**Open.**  none

## `vpush_ref`

- hash: c7f3bfee06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a reference to a section offset via a dummy symbol.

**Needs.**
none beyond the types

**Checked by.**
trivial

**Tried.**  nothing

**Open.**  nothing
