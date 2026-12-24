# source/frontend/gen/expr/atomic.c

## `gen_internal_call`

- hash: 64b3369505
- status: draft
- report: atomic-aggregate-result-left-in-register.md, atomic-aggregate-operand-not-passed-as-integer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces the top CALL_ARGC stack values by a call of helper NAME with them as arguments and pushes its result as a value of type CT (constant 0 if void).

**Needs.**
1. The CALL_ARGC top entries are the arguments, in order, with the callee below them after the rotate.
2. Each argument's type puts it where the helper reads it (same AAPCS class, size and alignment as the helper's parameter).
3. CT is something a return register holds as a value (not a struct or complex).
4. A narrow CT is extended before use, and retyping it to VT_INT loses nothing.
5. A 64-bit CT gets the register pair.
6. No argument is a pending comparison or jump value.
7. The call has a unique id and a call site even with no arguments.
8. Registers live across the call survive it, including values still on the vstack below.
9. The helper is treated as reading and writing any memory (address-taken locals and params reloaded).
10. Under nocode_wanted or without IR, nothing inconsistent is left.

**Checked by.**
1. atomic.c:306-307, 315; asm caller: arm-thumb-asm.c: asm_machine_call_name (at most one input).
2. NOTHING (broken: operand report).
3. NOTHING (broken: result report).
4. atomic.c:345-351 retypes to VT_INT (PROMOTE_RET has no definition); callers cast again (parse_atomic `result:`, inline_atomic_rmw gen_cast, tccasm.c vstore). Loses VT_COMPLEX (result report).
5. atomic.c:336-337 with put.c (dest type VT_LLONG marks the vreg 64-bit).
6. atomic.c:306 (vpushsym), vstack.c:256 for the top; deeper entries by the vstack invariant.
7. atomic.c:301, 320-321.
8. NOTHING here (no save_regs); relies on IR vregs and the register allocator.
9. atomic.c:337 emits an ordinary FUNCCALL; passes treat it as an unknown call (not verified pass by pass).
10. put.c: tcc_ir_put returns early for nocode_wanted; atomic.c:301 guards ir only for the id, later lines assume it.

**Tried.**
- 4: signed char, short, _Bool load/exchange/fetch/cas, with and without -minline-atomics (out/nar.c, out/nari.c): same.
- 5: 64-bit store/fetch_add/load with local helper definitions (out/nar.c): same.
- 1, 7: msr/mrs/nop asm calls (out/mc.c): same.
- 8, 9: not attacked specifically.
- 2: 4-byte struct store (out/sstore.c): same; float and double store/load (out/nar.c): same.
- 3: struct and _Complex short (out/sload.c, sxchg.c, cplx.c, s4.c; s4.c's loads print 0 0 and k() crashes): o0, atomic-aggregate-result-left-in-register.md (relaxed loads: atomic-relaxed-struct-load-dereferences-value.md).
- 2: 8-byte struct store (out/s8.c) and `_Complex short` store (out/cplx.c): o0, atomic-aggregate-operand-not-passed-as-integer.md.
- out/srel.c (relaxed struct load, no helper call): o0, atomic-relaxed-struct-load-dereferences-value.md.

**Open.**  -mfloat-abi=hard with float/double atoms not run (arguments and result may go in FP registers while the helpers use core ones). Conditions 8 and 9 are only lightly covered. Related bug outside this function: atomic-relaxed-struct-load-dereferences-value.md.

## `inline_atomic_rmw`

- hash: 13f92a5fcf
- status: draft
- report: inline-cas-punned-local-expected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Under -minline-atomics, replaces a 1/2/4-byte integer or pointer exchange, compare-exchange or fetch-op with
a `__tcc_ax_*` call plus the result computation (and CLREX and write-back on CAS failure), leaving the result on vtop.

**Needs.**
1. Only supported operations, sizes and types are expanded.
2. `ops[]` and `arith[]` follow the token order.
3. The ordering is at least as strong as requested; a non-constant order becomes seq_cst.
4. Order and weak arguments keep their side effects when popped.
5. `*expected` is read and written as the object really is, including a `&local` kept as a register variable.
6. `old` and `expected` are compared at the same width and extension.
7. Operands are values taken before the operation, even if they come from the atomic object itself.
8. `*expected` is written only on failure, and CLREX runs only then.
9. The branch emitted here does not disturb values pending on the vstack or the surrounding control flow.
10. `*_fetch` recomputes the new value with the right width and signedness.

**Checked by.**
1. 164-166, 204
2. 202-203, 267, 272-273
3. 119, 132-133, 209-210, 261
4. NOTHING for a volatile lvalue order (116-118 pops it without a load); calls are already emitted when popped
5. NOTHING for a `&local` cast to another type (216-219): see report
6. 235; 229 gives `expected` the atom's type, which fails only through 5
7. NOTHING explicit (263, 229: relies on gv copying an address-taken local)
8. 246-257
9. NOTHING explicit (247, 257)
10. 274-281; the final cast is in `atomic.c: parse_atomic`

**Tried.**
4. d.c with `volatile int mo`: same, but a lost volatile read cannot show in output.
5. a.c, g.c: hit. e.c (`__atomic_load`/`__atomic_exchange` through punned locals): no difference, little of this function ran.
7. b.c (`__atomic_add_fetch(&x, x)`, sub_fetch, CAS with expected == object, exchange of x into x): same.
9. d.c (CAS under `&&` and `?:`, comparisons pending, nested atomic as desired): same.
(6, 8, 10) c.c (signed/unsigned char, _Bool, CAS in loops): same.

**Open.**  Volatile order argument: from reading only, no load is emitted. Memory ordering (3) was not checked against the
backend's instructions or by running concurrent code. Pointer atoms and dead-code (CODE_OFF) callers were not tried;
line 257 can clear CODE_OFF. The backend `thumb_inline_atomic_call` was only partly read.

## `parse_atomic`

- hash: 2132e05706
- status: draft
- report: atomic-load-exchange-of-small-struct-wrong-result.md, atomic-8byte-struct-passed-by-struct-abi.md, atomic-aggregate-operand-not-passed-as-integer.md, atomic-aggregate-result-left-in-register.md, atomic-float-hard-abi-wrong-registers.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites+reports

**Says.**  Parses an `__atomic_*` builtin and leaves its result on the value stack, emitted as an inline access, an inline read-modify-write or a call of `__atomic_<op>_<size>`.

**Needs.**
1. The first argument is a pointer to a complete object of size 1, 2, 4 or 8.
2. Fetch-and-op targets are integers.
3. A non-scalar object (struct, union) is moved as an integer of its size: access, helper arguments, helper result.
4. The `expected` pointer's target has the object's size.
5. A deferred `&local` stays unmarked only if the argument is exactly that local's address, with no other code.
6. A deferred `&local` that is not kept is marked address-taken.
7. A nested atomic does not disturb the outer argument's deferred list.
8. Value operands are converted to the object type.
9. The result has the object's type, narrow values extended by their signedness.
10. `*ret` is written after the operation, so `ret` may alias `val`.
11. A float object travels in the registers the helper or inline sequence uses.
12. A non-constant or invalid memory order is no weaker than requested.

**Checked by.**
1. 457, 461 (a negative size of an incomplete type fails the power-of-two test; size 0 passes)
2. 462-463
3. NOTHING (reports above)
4. 471
5. 429-433
6. 443-447
7. 417-421, 449-451
8. 476, 480
9. 509, 541; `gen_internal_call` 344-351
10. 483-486, 542-547
11. NOTHING
12. `inline_atomic_access` 58-64, `atomic_pop_order` 115-119

**Tried.**
- 3: out/l4.c, l1.c, x4.c, abi8.c are `o0`; out/s4.c's release and relaxed struct stores printed right before its loads failed.
- 11: out/fx.c (float exchange, acquire load, release store; judge's default float ABI): same.
- 5-7: out/def.c (conditional, comma, `&x[1]`, `&s.b`, nested atomic; -minline-atomics): same; attacked, not guarded.
- 8-10: out/rmw.c (signed char and short op_fetch, _Bool, pointer exchange, `val == ret`): same.

**Open.**
- 11 under `-mfloat-abi=hard` was not run: helper results typed float may be expected in S registers.
- `double` objects and 8-byte load/exchange did not link (no `__atomic_*_8` in `lib/atomic.S`); the struct-return case is from reading only.
- Whether the missing 8-byte helpers are meant to come from the runtime was not checked.
- The unary `&` code that fills `deferred_addrtaken` (its limit of 4 included) was not read.

## `inline_atomic_access`

- hash: cb08ca4d61
- status: draft
- report: atomic-aggregate-operand-not-passed-as-integer.md, atomic-aggregate-result-left-in-register.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites an ARM __atomic_load/_load_n/__atomic_store of 1/2/4 bytes into a volatile LDR/STR (relaxed) or an LDA/STL helper call (other orders); returns 0 to fall back.

**Needs.**
1. IR on, not NOEVAL, size 1/2/4, token is load/load_n/store.
2. Order is read only if constant; otherwise or if invalid for the access it is seq_cst (load valid 0,1,2,5; store 0,3,5).
3. vtop is [ptr, order] / [ptr, value, order] on entry.
4. Relaxed path: access is volatile, so not merged or hoisted.
5. The value type is one a return register holds (struct/complex: open reports).

**Checked by.**  1. line 55-56. 2. lines 58-64. 3. parse_atomic (caller) template. 4. lines 85-101 (VT_VOLATILE). 5. NOTHING (open reports).

**Tried.**  5: struct/_Complex operands are covered by the open aggregate reports. Ran load/store of signed char, short, ushort, bool, float, pointer; relaxed/acquire/consume/seq_cst/release; a non-constant order, an order with side effects, an invalid order (a1.c, a2.c): same.

**Open.**  Order constants wider than int are truncated by (int) at line 60; the result is only a strength difference, not run.

## `atomic_pop_order`

- hash: 31dd7f196d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops the order operand and returns a constant order in 0..5, or seq_cst if non-constant or out of range.

**Needs.**
1. vtop is the order operand.
2. Result in 0..5 so atomic_order_flags may index with it.

**Checked by.**  1. callers in inline_atomic_rmw. 2. line 119.

**Tried.**  none

**Open.**  A constant above 2^31 is truncated by (int) before the range check (it can become 0 = relaxed, weaker than seq_cst); not run.

## `atomic_order_flags`

- hash: 20f4e8d60f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps an order 0..5 to the helper's flag bits (1 acquire, 2 release, 4 seq_cst).

**Needs.**
1. order in 0..5 (table has 6 entries).
2. Table matches C11 order meaning.

**Checked by.**  1. atomic_pop_order clamps (line 119). 2. table: relaxed 0, consume 1, acquire 1, release 2, acq_rel 3, seq_cst 7.

**Tried.**  none

**Open.**  cas with success and failure orders OR their flags (a3.c, same).

## `atomic_pop_reg`

- hash: f3dcd95995
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forces vtop into an integer register, copies it and pops it.

**Needs.**
1. vtop is an integer-class value (gv(RC_INT)).

**Checked by.**  1. callers' types; narrow/aggregate operands are the open reports.

**Tried.**  none

**Open.**  a3.c same.

## `inline_atomic_rmw_ok`

- hash: bf54dd11b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when an RMW atomic can be expanded inline: -minline-atomics, IR on, sized 1/2/4, token between exchange and nand_fetch, scalar integer or pointer type.

**Needs.**
1. option and IR on, not NOEVAL.
2. size 1/2/4.
3. token in range (exchange..nand_fetch, excludes load/store; the _n forms are mapped by parse_atomic).
4. type integer/pointer (not float).

**Checked by.**  1-2. line 164. 3. line 165 and tcctok.h order. 4. line 166.

**Tried.**  none

**Open.**  a3.c exercised cas/fetch/exchange at 1/2/4 bytes with all orders: same.

## `atomic_ptr_arg_inline`

- hash: 38b4aeeb66
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when a pointer argument is dereferenced inline only, so parse_atomic may leave `&local` unmarked.

**Needs.**
1. Agrees with the expansions actually taken: cas 'p' only when inline_atomic_rmw_ok; 'l' when rmw inline or an inline store.
2. The store condition equals inline_atomic_access's (IR, not NOEVAL, size 1/2/4).

**Checked by.**  1. lines 185-187 reuse inline_atomic_rmw_ok. 2. lines 188-189 duplicate lines 55-56 of inline_atomic_access (same tests, store token only).

**Tried.**  none

**Open.**  Duplicated condition checked by reading; local &y stores (a2.c lcl, lcl2) are same.
