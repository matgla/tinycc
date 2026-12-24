# source/frontend/gen/stmt/ret.c

## `gfunc_return`

- hash: 3dbf1f9480
- status: draft
- report: cleanup-attribute-runs-before-return-value-is-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Turns the converted return operand on vtop into the function's return: a copy into the sret buffer, or
registers plus RETURNVALUE, for composites, complex and scalars; pops it.

**Needs.**
1. vtop still holds the value the `return` operand had when it was evaluated (nothing wrote its source since).
2. vtop is already converted to func_type.
3. The body's convention (sret / r0 / r0:r1 / VFP) is the one its callers use.
4. A complex source without VT_LVAL is at most 8 bytes, or is a floating constant (one STORE moves it).
5. A source lvalue is addressed correctly at +off: frame, symbol, or register deref (not VT_LLOCAL).
6. Word copies are only done on addresses where word access is legal.
7. Interleaved or batched word copies do not clobber source bytes not yet read.
8. A register-packed load does not use LDRD/LDM on a misaligned source.
9. regpair composition yields the aggregate's byte image (padding aside).
10. regpair composition keeps volatile accesses volatile.
11. A recompiled body keeps its published zero-extension class at every return.
12. The exit hook runs after the value has been read.

**Checked by.**
1. NOTHING here; block.c: gen_return_emit does not settle it for cleanup attributes (open report).
2. block.c: gen_return_emit (gen_assign_cast), ret.c: check_func_return.
3. 230-232 (same gfunc_sret_fn as call.c).
4. 264 (floating constants only); NOTHING for other >8-byte non-lvalues.
5. 383, 569 (register deref); NOTHING for VT_LLOCAL.
6. 374, 538 (type alignment only, not address alignment).
7. 561-619 (structs, loads first); NOTHING for the complex path (interleaved; overlap would need invalid C or a caller bug).
8. 687-689 (type alignment and offset c.i, not the real address); NOTHING for symbol or packed-member addresses.
9. 115, regpair_pieces 64-72.
10. NOTHING (regpair_push_piece line 92 casts the qualifier away).
11. 727-728, 766-767; 734-735.
12. 202-210, and the sret/gv paths read before gen_return_value_now.

**Tried.**
- 1: out/clean.c (o0: scalar, struct, complex read after cleanup; the open report).
- 4: out/cplx.c `_Complex long long` constants and conversions, out/cplx2.c neg/conj/mul/conversions: same.
- 5: out/small.c va_arg, statement expression, assignment results: same. No program known to give VT_LLOCAL.
- 6, 8: out/mis.c 8-byte union and struct members at offset 1 of packed globals, static (r0:r1) and external: same;
  out/cplx.c packed `_Complex double`: same; out/scal.c packed scalars (function mostly not run).
- 7: out/big.c `g = f()` with f reading g, swaps through the destination: same.
- 9: out/rp.c mixed widths, scalar_storage_order, volatile pointee: same, but the judge said missed (43 of 280).
- 10: not observable from a hosted program.
- 11: out/zre.c callers before bodies: judge said missed, proves nothing about the recompile.
- 12: out/misc.c -finstrument-functions with empty hooks: same.

**Open.**
- Other failures met, all in open reports: out/sel.c (cond-complex-double-loses-imaginary-part.md),
  out/cshort.c (complex-narrow-int-arith-wrong.md), out/clean.c (the report above).
- Hard-float returns, x86_64 multi-register loop (714-724), RISC-V branch: not run.
- Condition 11 was not exercised with a real recompile.

## `gfunc_return_keep_zext_promise`

- hash: f1247cb7b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Masks the scalar or one-register value on vtop with the published return class mask (1/0xFF/0xFFFF) when the function being compiled already has func_ret_zext.

**Needs.**  1. The mask is an identity on every value the first body returned.
2. It is applied only where r0 holds an int-sized value (callers: scalar BYTE/SHORT/INT/BOOL, one-register struct).
3. The published class never widens across recompiles.

**Checked by.**  1. ret.c: callers, function.c:1814 (a recompile only narrows the class); same source gives same returned values.
2. ret.c:766-768 (bt test), ret.c:727-728 (ret_nregs == 1).
3. function.c:1814 (`ir->ret_zext_class < func_ret_zext`).

**Tried.**  Nothing is NOTHING. Programs with static/inline small-return functions (c1, d1, e1) never reached lines 36-37.

**Open.**  Lines 36-37 never ran: I could not make a function be recompiled under a published class. Pointer or enum returns (bt not in the list) are not masked; not examined.

## `regpair_pieces`

- hash: 6d8e42af7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Flattens an aggregate into at most 8 (offset,size) scalar pieces, 8-byte scalars as two 4-byte words; -1 when it cannot (union, bit-field, vector/complex, misaligned or oversize member, unknown array bound).

**Needs.**  1. Every member is covered by a piece with its natural alignment, within 8 bytes.
2. Piece count never exceeds out[8].
3. Anything not representable returns -1 so both users fall back.

**Checked by.**  1. ret.c:71-73 (size set, base % size, base+size > 8), :64-67 (union, bit-field), :56 (array bound).
2. ret.c:72 (`n + 2 > 8` for size 8, `n + 1` otherwise).
3. ret.c:51-52 propagates n < 0 through every loop.

**Tried.**  Nothing is NOTHING. Structs of char/short/int/float/double, nested struct arrays, packed-free layouts: b1, c2 agree with hosts.

**Open.**  Packed structs and zero-size members returning exactly 8 bytes were not run. Lines 52, 55-60, 65, 73 not reached.

## `regpair_push_piece`

- hash: 6dad868586
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: pushes the unsigned SIZE-byte value at byte OFF of the aggregate lvalue, widened to u32.

**Needs.**  none beyond the types

**Checked by.**  n/a (b1: 16 of 16 lines ran, results agree)

**Tried.**  No program needed.

**Open.**  nothing

## `regpair_compose_return`

- hash: 14c8ca92fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces the aggregate lvalue on vtop by the 64-bit r0:r1 value assembled from per-member loads (shifted into place, OR-ed), returning 0 when the aggregate is not decomposable.

**Needs.**  1. vtop is an lvalue of TYPE when it is read.
2. Each piece lands in its own bit field of its word: off%4*8 shift, word 1 shifted by 32.
3. Padding reads as zero; no member is read twice or dropped.
4. The return is 0 (nothing changed) when regpair_pieces fails, so the caller's plain 64-bit load runs.

**Checked by.**  1. ret.c:115 (`vtop->r & VT_LVAL`).
2. ret.c:128-132, :140-144.
3. ret.c:125 partitions pieces by word; pieces are disjoint by regpair_pieces.
4. ret.c:115.

**Tried.**  Nothing is NOTHING. Struct layouts with char/short/int/float/double members, char arrays, nested struct arrays, 8-byte struct round trips (b1): hosts agree at every level.

**Open.**  Line 116 (pass disabled) and 138 (empty word, !any) never ran. The vtop lvalue that is a vreg-held aggregate (not VT_LOCAL memory) was not tried.

## `regpair_store_call_result`

- hash: 92025e9242
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the 64-bit call result on vtop piece by piece into the frame slot at ADDR (two words in the fallback) and pops it.

**Needs.**  1. ADDR is a slot of at least the aggregate's size, in the same layout as regpair_pieces.
2. Same piece set as the callee's compose (both use regpair_pieces, same pass switch).
3. Fallback pieces[0].size and pieces[1] are initialised before use.
4. Shift and truncation per piece match compose's inverse.

**Checked by.**  1. call.c: regpair_store_call_result's caller allocates addr for s->type.
2. ret.c:159 and :115 test the same pass switch and the same function.
3. ret.c:161-162 sets off/size of both used pieces (chained assignment).
4. ret.c:171-181, vstore truncates to the piece type.

**Tried.**  Nothing is NOTHING. b1 (6 struct kinds returned and read back) agree; d2 ran 22 of 24 lines.

**Open.**  Fallback lines 161-163 in a struct with n < 0 are not reached by a regpair callee because the callee needs size 8 and a union or bit-field was not returned by a regpair function in my programs (d2 bitfield/union struct did not take the regpair route).

## `gen_return_value_now`

- hash: d65b018b70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Under -finstrument-functions, materialises an lvalue return value into a vreg, emits the exit hook, then emits RETURNVALUE of vtop.

**Needs.**  1. Without instrumenting it is exactly RETURNVALUE vtop.
2. The value survives the hook call: lvalues loaded first, no live flags (VT_CMP/VT_JMP) at vtop.
3. The LOAD uses vtop's own type (width/volatile).

**Checked by.**  1. ret.c:199 conditions.
2. ret.c:202-211 for lvalues; the scalar caller already runs tcc_ir_codegen_cmp_jmp_set (ret.c:769) and the struct caller has gv'd.
3. ret.c:206 dest.type = vtop->type.

**Tried.**  Nothing is NOTHING. e2/b3: comparison, char, long long, volatile returns with the hook; results agree. b3/e2 ran the instrumented path (lines 200-202, 211-212); its lvalue branch (205-210) was not reached. a3.c (same idea) is rejected: its `#pragma comment(option, ...)` is not under `#ifdef __TINYC__`, so the hosts refuse it.

**Open.**  The lvalue branch is only reachable from the fp.c caller (builtin return path), which I did not drive.

## `check_func_return`

- hash: 96c877fc3e
- status: draft
- report: inlined-main-loses-implicit-return-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  At the end of a non-void, non-naked function, emits an implicit return 0 for int main, else a once-only warning that it might return no value (skipped in the late recompile).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program needed. a2, b2 cover the normal return path; known report inlined-main-loses-implicit-return-zero concerns the inlined main.

**Open.**  Known report concerns this behaviour for inlined main.
