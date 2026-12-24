# source/frontend/gen/builtin/call.c

## `try_inline_multi3`

- hash: 8e105c6c92
- status: draft
- report: multi3-store-misaligned-result.md, byval-stack-struct-ldrd-packed-source.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  At -O1+ it replaces a call `__multi3(a, b)` on 16-byte structs by an inline 128-bit product written to the call's result lvalue, and returns 1.

**Needs.**
1. The callee is the 128-bit multiply on two 64-bit halves, low first.
2. Arguments, parameters and result are 16-byte structs; the arguments are addressable; the result is by sret.
3. Every FUNCPARAMVAL of this call, the sret one too, is removed, and no other.
4. The word products and carries give the low 128 bits.
5. Operand storage still holds the argument values when it is read (after all arguments are evaluated).
6. No operand is read after a result half is written.
7. Operand loads are not wider-aligned than the operand's address.
8. Result stores are not wider-aligned than the destination's address.
9. A volatile operand or destination is accessed as the by-value call would access it.

**Checked by.**
1. Line 307 (name only) and 310 (size only); the name is reserved to the implementation.
2. Lines 307, 310-311.
3. Lines 320-327 (call_id match).
4. Lines 336-375.
5. call.c: pin_call_arg_temp_slot at argument emission (for temporaries); not verified that it holds with no FUNCCALL.
6. Lines 336-377 (both halves are values before the stores at 381, 386).
7. NOTHING explicit: m3_load (192) keeps the SValue's `underaligned` but drops the type's alignment.
8. NOTHING: report multi3-store-misaligned-result.md.
9. NOTHING: m3_load/m3_half_of_top replace the type, dropping VT_VOLATILE; operand words are read more than once.

**Tried.**
5: statement-expression, inline-returned, conditional and compound-literal arguments (out/temps.c): same.
6: result aliasing an operand, global, array element, overlapping +8 pointer (out/alias.c), loop with nested calls (out/selfmod.c): same.
7: packed type through odd pointers (out/packed_type.c): loads were LDR pairs (O2 disassembly), the fault was the store. Packed members at O1 (out/pm2.c disassembly): LDR. out/pm2.c and out/packed_member.c fault at -O0 in argument passing, so the judge cannot test 7 with them.
9: not run; the difference is not visible in program output.

**Open.**  Line 312/315 refusal paths never ran. Packed global or local (symbol/frame) operands not tried for 7. -freverse-funcargs not tried. Separate bug found on the way, in another function: byval-stack-struct-ldrd-packed-source.md (out/byval_packed.c).

## `inline_into_giant_caller`

- hash: 5ca298ace9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 (do not auto-inline) for a small leaf callee longer than the callee-token limit in a caller longer than the giant-caller limit; "1" only keeps a call, which is always safe.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  i1.c, i3.c, i4.c (verifier): the predicate ran on every auto-inline decision (the giant-caller limit itself not reached), judge same.

**Open.**  nothing.

## `inline_inside_wrapper`

- hash: eb8b1ffbb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any active expansion level is a wrapper; used only to skip the per-caller cap, a heuristic.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  i3.c (verifier): wrapper wrap() expanded inside wrapper wrap_outer(), 7 of 8 lines, judge same.

**Open.**  nothing.

## `inline_body_budget_free`

- hash: 404b075dac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the body is exempt from the nested-inline token budget (tiny, or non-wrapper small leaf); budget only, no semantics.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  i1.c, i3.c, i4.c (verifier): nested expansions, the tiny-body return; judge same.

**Open.**  nothing.

## `inline_inside_moved_body`

- hash: 45812fe6bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if an enclosing expansion is a few-callers or called-once body; relaxes the few-callers count, a heuristic.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  i4.c (verifier, -O2 few-callers fewer()): ran, the parent loop body (84-87) not; judge same.

**Open.**  nothing.

## `inline_wrapper_cap_hit`

- hash: 6c4aeeb085
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a wrapper / sret-loop callee has been expanded INLINE_WRAPPER_PER_CALLER times in this caller; resets the count on a new caller generation.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  i3.c (verifier): wrapper called 4 times in one caller, 8 of 8 lines; judge same.

**Open.**  nothing.

## `gen_ir_void_call_args`

- hash: b20f1a53a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits FUNCPARAMVAL for each arg plus FUNCCALLVOID to a helper symbol; pushes no result.

**Needs.**
1. argc args are valid SValues with vr/r consistent.
2. vstack has room for the helper symbol.
3. call id is fresh (next_call_id++) so params pair with the call.

**Checked by.**
1. callers (fortify.c, gen_vfp_ret_transfer) build args from vtop copies; no check in the function.
2. vpush_helper_func checks vstack overflow.
3. line 109 takes the id before any put.

**Tried.**  call_id pairing exercised by memmove/memchr program out/a3.c (13/13 lines ran, same).

**Open.**  Fortify path not run; arg evaluation order is the caller's.

## `gen_vfp_ret_transfer`

- hash: 7ca966e31b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits a __tcc_vfp_ret_ld/st helper call moving `words` VFP words to/from *ptr and returns its call id (read before the call is emitted, line 141, correct).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  h1.c (`// float-abi: hard`: V3/D2/F4 HFA returns from mk3/mkd (two returns)/mk4 and an HFA argument+return add3, both the caller's store at call.c:3399 and the callee's exit load at function.c:1304) judged same at every level, 10 of 10 lines ran.

**Open.**  nothing.

## `nop_or_rollback_call_params`

- hash: 3dac76e1b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  NOPs the FUNCPARAMVAL instructions of call_id from the first-param index, or rolls the IR stream back to before the args if none were emitted.

**Needs.**
1. every FUNCPARAMVAL of call_id lies at or after ir_idx_before_first_param.
2. Instructions emitted between the params (argument side effects) must be kept.
3. In the rollback case nothing but the arguments was emitted since ir_idx_before_args.

**Checked by.**
1. line 160 scans [first_param, end); caller records the index before the first param.
2. line 162-167 NOPs only matching params, others stay.
3. NOTHING (caller string.c decides which index is passed).

**Tried.**  out/a3.c: memchr and memmove folds with side-effecting args (next()); all levels agree with hosts (line 173, the rollback, did not run).

**Open.**  Rollback branch (173) not reached; operand pool is not truncated there (harmless leak).

## `m3_load`

- hash: d02ce02c1c
- status: draft
- report: multi3-store-misaligned-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes an lvalue of type t at byte offset ofs inside aggregate *agg.

**Needs.**
1. the aggregate lvalue's address is aligned for the access type (word for u32, 8 for the u64 form used by callers).
2. type is a plain integer type.

**Checked by.**
1. NOTHING: m3_is_ti checks only the size 16, not the alignment or the packedness of the source/result; known on the store side in multi3-store-misaligned-result.md.
2. callers pass VT_INT|VT_UNSIGNED / u64.

**Tried.**  out/a1.c: a __multi3 call with packed-member operands (1-byte aligned): judge `error`, tcc -O0 does not link (undefined symbol __multi3: -O0 keeps the call and the runtime has no __multi3), so it ran nothing and shows nothing about alignment; out/a2.c aligned case: same, all lines ran. out/a4.c (verifier: a2.c with P packed): `o0`, -O0 HardFaults on `ldrd lr,r1,[r4,#8]` with r4 = p+1 in f (stack copy of b), the known byval-stack-struct-ldrd-packed-source.md; the -O1 expansion is not separable there.

**Open.**  Whether the O1 u64 loads of an under-aligned source (m3_half_of_top / lines 368-369 of the caller) fault is not shown apart from the known reports.

## `m3_prod`

- hash: 44c07eb70b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes (u64)a.word[i]*(u64)b.word[j].

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `m3_hi32`

- hash: 5217682253
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Shifts the top u64 right by 32.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `m3_set`

- hash: 8d4ffbabf1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops the stack top into temporary t.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `m3_push_result`

- hash: c314589cdf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes the call's result lvalue with the NRVO vreg if any.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `m3_half_of_top`

- hash: c56d4ff01d
- status: draft
- report: multi3-store-misaligned-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns the struct lvalue on top into its u64 half at ofs.

**Needs.**
1. the aggregate lvalue's address is aligned for the access type (word for u32, 8 for the u64 form used by callers).
2. type is a plain integer type.

**Checked by.**
1. NOTHING: m3_is_ti checks only the size 16, not the alignment or the packedness of the source/result; known on the store side in multi3-store-misaligned-result.md.
2. callers pass VT_INT|VT_UNSIGNED / u64.

**Tried.**  out/a1.c: a __multi3 call with packed-member operands (1-byte aligned): judge `error`, tcc -O0 does not link (undefined symbol __multi3: -O0 keeps the call and the runtime has no __multi3), so it ran nothing and shows nothing about alignment; out/a2.c aligned case: same, all lines ran. out/a4.c (verifier: a2.c with P packed): `o0`, -O0 HardFaults on `ldrd lr,r1,[r4,#8]` with r4 = p+1 in f (stack copy of b), the known byval-stack-struct-ldrd-packed-source.md; the -O1 expansion is not separable there.

**Open.**  Whether the O1 u64 loads of an under-aligned source (m3_half_of_top / lines 368-369 of the caller) fault is not shown apart from the known reports.

## `m3_is_ti`

- hash: b94994e148
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a 16-byte struct (alignment not checked).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `m3_local`

- hash: 0e02fe7b9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates an anonymous 4- or 8-byte frame slot with a fresh variable vreg and fills `sv` as an lvalue of type `t`; returns 0 if no vreg is available.

**Needs.**
1. `t` is a 32-bit or 64-bit scalar (size 4 or 8 matches `t`).
2. The slot is aligned for its size (8 for u64).
3. A failure returns 0 before any frame state changes.
4. The caller drops the rewrite when it returns 0 (earlier locals stay allocated, which is harmless).

**Checked by.**
1. The only caller, `try_inline_multi3`, passes u64 or u32 (call.c:313).
2. `tcc_ir_frame_alloc(loc, size, -size)`: the mask `-size` aligns.
3. Lines 264-266: the vreg is taken first, then the early return.
4. call.c:313-315.

**Tried.**  `out/m3a.c` (unsigned __int128) is not a valid program for this target: tcc, like arm-none-eabi-gcc, has no __int128 on 32-bit ARM (judge: error). `out/m3b.c`: 128-bit multiply at -O1/-O2/-Os, results written over an operand, repeated in a loop. Same as the hosts. Line 266 (the vreg failure) did not run.

**Open.**  The vreg-allocation failure path is not exercised.

## `m3_get64`

- hash: b97ca80956
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes the u32 local `v` zero-extended to u64.

**Needs.**  none beyond the types (`v` is unsigned 32-bit, so the cast zero-extends).

**Checked by.**  The callers pass only the locals W1, W2, L1 and L0, all declared u32 (call.c:313).

**Tried.**  `out/m3b.c`.

**Open.**  nothing

## `m3_set32`

- hash: b9074daef7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops the u64 on top of the stack into u32 local `v`, keeping bits sh..sh+31.

**Needs.**
1. The stack top is an unsigned 64-bit value, so the shift is logical.
2. `sh` is 0 or 32.

**Checked by.**
1. Every caller pushes `T` (u64) or a u64 expression (call.c:338-354).
2. The calls use only 0 and 32 (call.c:339-354).

**Tried.**  `out/m3b.c`: operands with carries across both words (0xffff.. and mixed values). Same as the hosts.

**Open.**  nothing

## `yasc_result_arg_mask`

- hash: 0d66382b51
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The mask of parameters a view result borrows from, or 0 when the declared result stands.

**Needs.**  none beyond the types (0 is the safe answer; a wrong non-zero mask only widens a result's writability, which `yasc_call_result_access` limits again).

**Checked by.**  Line 401 returns 0 for non-pointers, for non-views and for owned or unchecked results. Line 404 returns 0 for static sources.

**Tried.**  Only the ordinary C path ran in Sonnet's programs. out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): same, 7 of 8 lines (not 405).

**Open.**  A borrows(static) result (line 405) was not run.

## `yasc_result_level`

- hash: f9920dd5ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recursively sets `const` on level `t` of the result when any source argument has `const` at that level; a source chain that ended also counts as const. Otherwise it clears `const`.

**Needs.**
1. `nsrc <= YASC_BORROWS_MAX_PARAMS`, so that `next[]` does not overflow.
2. A level absent in a source (chain ended) makes the result const at that level.
3. The result's own levels beyond the common depth keep their type.
4. Clearing `const` at line 438 is only right when the declared result is allowed to lose it: a declared `const char *` result with all-non-const args becomes `char *`. This is the intended C23 strchr behaviour.

**Checked by.**
1. The callers fill `src[]` from the mask bits, which are below YASC_BORROWS_MAX_PARAMS (call.c:450, 1u << k).
2. Lines 418-422.
3. Lines 427-434.
4. By design (comment at 393-397); `yasc_result_arg_mask` limits it to borrowed-from-params views.

**Tried.**  out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): same, 11 of 20 lines (not the chain-ended and deeper-level lines 420-436).

**Open.**  Level 0 `t->t &= ~VT_CONSTANT` also clears const on a non-pointer leaf for a result type that is, for example, `const char *` where the sources are `char *` of mixed volatility: not examined. `const` of the leaf is cleared even when the declared target type is a `const` struct. Not tried.

## `yasc_call_result_access`

- hash: 2f46386b91
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites the call's result pointer type so each pointed-to level is const iff any passed argument for the borrowed parameters is const there.

**Needs.**
1. Every parameter of `mask` was seen (passed).
2. Each such argument is a pointer or an array and not a slice.
3. `rt->ref` is non-NULL.
4. The new pointer node keeps the yasc flags and the borrow code.

**Checked by.**
1. Line 448.
2. Lines 455-458.
3. NOTHING in this function. Callers: `yasc_result_arg_mask` checks `rt->ref` (line 401); `yasc_call_select` checks `!rt->ref` (line 539). So both callers ensure it.
4. Lines 466-467.

**Tried.**  out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): same, 14 of 18 lines.

**Open.** `args[k].t` for a variadic or K&R call is not looked at.

## `yasc_sel_own_param`

- hash: 6febf97323
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether `var` is the body parameter that chooses the result of the function being compiled.

**Needs.**
1. `var` is a body parameter of the current function, not an inlined callee's one.
2. The chooser parameter is found in the current function's type.
3. A false answer is the safe one: it turns FWD into FLOW or PROVEN.

**Checked by.**
1. Line 485: `YASC_BODY_PARAM`, `in_inline_expansion`.
2. Line 489 compares the token numbers of the chooser and `var`. A same-named local shadowing the parameter in an inner block gets a different `Sym` but the same `v`; `yasc_vtop_var()` returns the `Sym` of the identifier, and line 485 needs `YASC_BODY_PARAM` on it, which a shadowing local does not have.
3. NOTHING needed.

**Tried.**  out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): the forwarding call ran 6 of 8 lines: same.

**Open.**  Line 487: the loop does not bound `pa` by the parameter count; it ends at the list end, fine.

## `yasc_sel_mask`

- hash: e9b0bc7e03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  `YASC_RA_SEL | (1u << k)` for the first parameter marked YASC_PARAM_SEL (k below the maximum), else 0.

**Needs.**  none beyond the types (0 = not a choosing function; a selector at k >= YASC_BORROWS_MAX_PARAMS is silently ignored, so such a call gets no selection treatment).

**Checked by.**  Loop bound at line 496.

**Tried.**  out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): same, 6 of 6 lines.

**Open.**  A selector parameter beyond the maximum count is dropped without a diagnostic; whether the declaration is rejected earlier was not checked.

## `yasc_sel_arg`

- hash: 0cbfa2b558
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  Classifies the argument at vtop for the choosing parameter as NULL, PROVEN (non-null), UNPROVEN, FWD (the caller's own chooser handed on) or FLOW (a `?` pointer which -Wlifetime must see tested), and stores the variable in `slot->ref`.

**Needs.**
1. NULL only for a real null pointer constant.
2. PROVEN only for something that cannot be null: an array, `&local`, the address of a global symbol, a non-`?` checked yasc pointer.
3. An address with an offset into a global or local is still non-null (line 513 also accepts `VT_CONST|VT_SYM`, which has a constant offset that cannot null it).
4. Anything else is UNPROVEN or FLOW.
5. `slot->ref` is set only when the variable is the whole argument.

**Checked by.**
1. `is_null_pointer`, line 507.
2. Lines 509, 513, 525.
3. Line 513 requires `!(r & VT_LVAL)`.
4. Lines 511, 520.
5. `yasc_vtop_var` checks that; it is only called when `VT_LVAL`.

**Tried.**  out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): same, 17 of 21 lines.

**Open.**  A VT_LOCAL non-lvalue is the address of a local, but with a `VT_LOCAL` base and an `(char*)&x - K` offset it could in principle be forged to null: not realistic. `(int *)0 + 0` folded forms of a null constant are classified by `is_null_pointer`, which requires VT_CONST without a sym; a null pointer with a nonzero type like `int *` is not the null (pointed type must be void), so `(int*)0` is UNPROVEN (diagnosed), the safe side.

## `yasc_call_select`

- hash: 1d5e7029a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  Rewrites a result type of a choosing function: the declared result for a null argument, otherwise a borrowed view of the argument (as writable as it), with lifetime notes; diagnoses unprovable arguments.

**Needs.**
1. The choosing parameter was passed (`seen` bit).
2. For a nullptr argument the declared (owned) result stands.
3. FWD: the result kind equals the caller's own result kind, else error.
4. UNPROVEN gets an error.
5. The rewritten node drops OWNED/FRESH/DROP/TAKEN and gets the borrow code `1 << k`.
6. The lifetime call record gets the choice only when -Wlifetime is on and `call_id >= 0`.

**Checked by.**
1. Line 539.
2. Line 539.
3. Lines 544-551. An owned/borrowed mismatch and different deallocators are the cases it tests.
4. Lines 556-570.
5. Lines 571-574.
6. Lines 552, 576.

**Tried.**  out/ysel.c (verifier: yasc stated output, a `buf ? borrows(buf) : owned(free)` function called with an array, with nullptr and forwarded by a second such function; a `borrows(p)` view function with a writable array and a string literal): same, 17 of 26 lines (not the UNPROVEN error path). The `tcc_yasc_rule` call at 561 is an error and does not stop the rewrite, which is fine as the compile fails.

**Open.**  Line 544: FWD with a `?` in a yasc result of the caller compares only OWNED, not VIEW/MAYBE; not examined. Line 539 with `!rt->ref` returns silently (a non-pointer result type for a choosing function: not checked whether the declaration rejects it).

## `redirect_call_to_tcc_helper`

- hash: 42c18c9185
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  Replaces a call's params by a call to a `__tcc_*` helper with the saved args, copies the lifetime record, and leaves the helper's result on the stack in place of the callee.

**Needs.**
1. Old params are removed or rolled back (`nop_or_rollback_call_params`).
2. The new call has the same arguments and result type.
3. The callee stays at `vtop[-1]` and the result at `vtop`.
4. The helper has no asm label and the declared function is the library one.

**Checked by.**
1. Line 587.
2. Line 588 by construction.
3. Line 590 (as in the original post-call path).
4. NOTHING here. This is the known string-calls reports.

**Tried.**  `out/mc.c`: memcmp with one constant argument at -O1+; the function did not run. out/redir.c (verifier: memcmp(p,q,1), strlen, strchr of non-constant arguments): same, 7 of 7 lines.

**Open.**  nothing

## `inline_expansion_in_progress`

- hash: 9aea5a9c08
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  Whether `sym` is already one of the bodies being expanded, so a recursive expansion is refused.

**Needs.**
1. The stack of expanding symbols is valid up to `inline_expansion_depth`.
2. Depth beyond `INLINE_NEST_MAX` is clamped, so entries beyond are not read.
3. A "no" must not be wrong: mutual recursion A->B->A is found as long as every level is recorded.

**Checked by.**
1. Line 605 clamps the depth.
2. Line 605.
3. Loop lines 606-608 over all recorded levels. When the depth exceeds INLINE_NEST_MAX the oldest entries are not recorded, so the answer can be "no" for a symbol deeper than that: the caller must stop nesting at the limit (not checked here).

**Tried.**  `out/knr.c`: a self-recursive static function called with a variable bound, at -O1/-O2/-Os. Same as the hosts.

**Open.**  Depth above INLINE_NEST_MAX in the caller.

## `inline_knr_arg_needs_conversion`

- hash: 4556f049ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  Whether a promoted K&R-call argument needs a conversion to bind to an arithmetic parameter.

**Needs.**
1. A non-arithmetic or array/vector/complex parameter answers 0 (no conversion; the caller handles it separately).
2. Same base type and signedness answers 0.
3. A difference in base type or signedness answers 1.

**Checked by.**
1. Lines 617-620.
2. and 3. Line 621 compares BTYPE and UNSIGNED.

**Tried.**  `out/knr.c`: K&R functions with signed char, short, float, unsigned char, unsigned short, long long parameters, called with promoted ints, doubles, and out-of-range values, at -O1/-O2/-Os. Same as the hosts.

**Open.**  An `int` argument to a `long` parameter on 32-bit (same BTYPE) was not distinguished from `unsigned long`; the UNSIGNED bit covers it. A struct-typed K&R argument is not considered. `arg` having VT_COMPLEX with a complex parameter answers 0 by line 617: the known always-inline complex report covers it.

## `call_result_discarded`

- hash: 2388a9d5ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  True when the call whose callee is at vtop is a whole expression statement, so nothing reads its value.

**Needs.**
1. The next token is `;`.
2. The call is the first thing on the statement's base.
3. A "yes" must be right: `(void)f();`, `for (f(); ...)`, `x = f();` and `a, f();` must differ as the code needs.

**Checked by.**
1. `tok == ';'`.
2. Line 630: `vtop - 1 == discarded_call_vtop`, set by the statement parser.
3. The setting of `discarded_call_vtop` elsewhere (not read here).

**Tried.**  `out/mc.c`, `out/knr.c`: statement-level calls (`memcmp(p, "ab", 2);`) next to assignments. Same as the hosts. Both lines ran.

**Open.**  The statement-parser side that sets `discarded_call_vtop` was not read, so a stale pointer after an inner statement expression is not ruled out.

## `fe_whole_var`

- hash: 08da1597f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: decision

**Says.**  The variable `sv` is as a whole (not a member, element or dereference), else NULL.

**Needs.**
1. An lvalue with a named non-anonymous symbol that is not a struct tag.
2. The symbol's base type and array bit equal the value's, and the `ref` is the same.
3. A "NULL" is the safe answer for its callers.

**Checked by.**
1. Line 648.
2. Lines 649-650. A same-type member access of a struct whose first member is the same type and `ref` would pass: `s.first` with `s` being a pointer-to-struct... the `sym` of a member access is kept (see `yasc_vtop_var`'s comment), but for a pointer member `p->q` where the type of the member equals the type of `p` (a linked list `struct n { struct n *next; } *p; p->next`): types `struct n *` are the same, and `ref` the same.
3. NOTHING needed.

**Tried.**  out/memacc.c (verifier: `// diag: -Wsizeof-pointer-memaccess`, `memset(p, 0, sizeof(p))` warned, `sizeof(*p)` not): same, 6 of 6 lines.

**Open.**  `p->next` where `p` is a `struct n *` and `next` is a `struct n *`: `sv->sym` may stay `p` with the type unchanged, so `fe_whole_var` would return `p` for `p->next`. Unlike `yasc_vtop_var`, this one has no check that sv->r says "whole variable". Whether the dereference resets `sv->sym` (as vtop->sym in `gen_op` or `indir`) was not read. Needs a read of the caller before a program.

## `fe_note_sizeof`

- hash: e3481a36cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the last parsed sizeof's operand variable, type and span, and warns -Wsizeof-array-argument for a sizeof of an array-declared parameter.

**Needs.**  1. op (vtop[1]) is the sizeof operand just popped, so fe_whole_var's sym/type check is about it
2. s->a.param_array only for parameters declared as arrays
3. fe_sizeof_seq counts each sizeof exactly once

**Checked by.**  1. primary.c line 533: caller passes &vtop[1] right after expr_type; for `sizeof(type)` the TOK_SOTYPE path leaves a pushed value (a3.c stale-slot probe showed no false match). 2. line 661. 3. line 657.

**Tried.**  a3.c: bzero/memset with sizeof(int) after a call that left `q` in the stale slots: no false same-expression warning.

**Open.**  nothing

## `fe_memaccess_begin`

- hash: 8a35222301
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Selects the memaccess table entry by (optionally __builtin_-stripped) callee name when the warning is on and checks are wanted; clears state.

**Needs.**  1. only a direct function callee
2. name match is exact
3. state zeroed when fn set

**Checked by.**  1. lines 706-708 (caller also passes NULL unless direct). 2. line 713. 3. lines 704-717 (arg_* cleared).

**Tried.**  a2.c/a4.c ran memset/memcpy paths.

**Open.**  a user function named like a libc one is matched by name as gcc does; not examined.

## `fe_memaccess_arg`

- hash: ad93e56991
- status: draft
- report: sizeof-memaccess-warns-on-sizeof-arithmetic.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the pointer arguments (sym, type, span) and for the length argument whether it is a lone sizeof.

**Needs.**  1. have_size only when the whole argument is the sizeof
2. i indexes the argument of the call in order
3. fn non-NULL

**Checked by.**  1. line 730 checks first token, one sizeof, next token ',' or ')': NOT that the argument is only the sizeof. 2. call.c line 2004 nb_args. 3. line 2003 `ck->ma.fn`.

**Tried.**  a1.c: `sizeof p + 1`, `sizeof p * n`, `sizeof p - 1` warned (o0). See report.

**Open.**  The parenthesised `(sizeof p)` is a missed warning (started_sizeof false); gcc warns. Low value.

## `fe_memaccess_end`

- hash: 7321649f24
- status: draft
- report: sizeof-memaccess-warns-on-sizeof-arithmetic.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits the same-expression / same-pointer-type warnings for the first pointer argument that matches the length's sizeof.

**Needs.**  1. have_size really means the length is a lone sizeof (see fe_memaccess_arg)
2. arg index in range before arg_type[i] read
3. warn only when the match is real

**Checked by.**  1. NOTHING in this function (line 746 trusts have_size) -> wrong warning, see report. 2. line 753 (i<0 short-circuits before the dereference; arg_type[-1] address is only formed). 3. lines 758, 765.

**Tried.**  a1.c shows 1; a4.c `sizeof(p)/sizeof(p[0])` is silent (seq0+2).

**Open.**  nothing

## `call_arg_checks_begin`

- hash: 6838776dda
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates and chains the per-call check record when a format or memaccess check applies, else NULL.

**Needs.**  1. NULL only when neither check is active
2. record chained for unwind

**Checked by.**  1. line 1437. 2. lines 1442-1443.

**Tried.**  nothing

**Open.**  nothing

## `call_arg_memaccess`

- hash: afe9814671
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses argument NB_ARGS with expr_eq while noting whether it began with sizeof and its token span.

**Needs.**  1. started_sizeof, seq0 and span are taken before the argument parse

**Checked by.**  1. lines 1450-1457.

**Tried.**  a1-a4

**Open.**  nothing

## `call_arg_checks_end`

- hash: 7abc38ded2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Finishes format and memaccess checks, unchains and frees the record.

**Needs.**  1. ck is the head of call_checks_live
2. freed once

**Checked by.**  1. calls nest strictly in unary_funcall (call.c 2162); error paths go to unwind. 2. line 1467.

**Tried.**  nothing run on the error path

**Open.**  error path through longjmp not exercised

## `call_arg_checks_mark`

- hash: 5a111c36e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the live-check chain head.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `call_arg_checks_unwind`

- hash: ef1e226e9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees checks pushed since MARK after an error recovery.

**Needs.**  1. mark is an element of the chain (or NULL)

**Checked by.**  1. recover.c line 154 takes the mark at the arming point; chain only grows by push/pop.

**Tried.**  none

**Open.**  error recovery not exercised

## `unary_funcall`

- hash: b6a9304941
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wraps the call body with sprintf-chk, object-size, fortify and attribute bookkeeping and result requalification.

**Needs.**  1. begin/end pairs of oc and fc are balanced on every path
2. pending_call_temp_slots restored
3. callee_ft read before the body changes vtop

**Checked by.**  1. lines 3532-3546 (early return at 3525 precedes any begin). 2. lines 3527 and 3553. 3. lines 3538-3539.

**Tried.**  no program: the file's other functions were the target; none of these show in the diagnostics probes

**Open.**  chk_implicit_call and body interplay not examined; the function is mostly delegation.

## `funcall_va_pack_clone`

- hash: 15f688ccec
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: reports

**Says.** It creates a specialized non-variadic clone of a variadic inline function that uses `__builtin_va_arg_pack()`, binds the variadic call arguments as named parameters of the clone, rewrites the clone body to reference those parameters, and retargets the call (vtop, call_func_sym, s, sa) to the clone.

**Needs.**
1. The callee symbol passed in is the same `Sym *` that owns the `InlineFunc` entry in `tcc_state->inline_fns[]` (pointer identity, not alias or redeclaration).
2. The `InlineFunc` has a non-NULL `func_str` body token string.
3. The number of named parameters counted from the callee type equals the number of fixed arguments before the variadic tail in the captured call token stream.
4. The variadic argument tokens parse as expressions whose resulting types are valid for the target calling convention as clone parameters.
5. The clone body's identifier ordinal (advanced by `t >= TOK_UIDENT`) matches the numbering the inline expansion free-name walker uses.
6. Each `__builtin_va_arg_pack()` in the body appears as `TOK_builtin_va_arg_pack` immediately followed by `(` and `)`.
7. The clone's `func_args` field matches the target ABI's register/stack allocation for the variadic parameter types.

**Checked by.**
1. NOTHING (the caller at `call.c: unary_funcall_body` L1964-1966 checks `func_va_arg_pack` and `VT_INLINE` on the type, but not that `call_func_sym` is the `InlineFunc` owner).
2. L1105 (`if (orig_fn && orig_fn->func_str)`).
3. NOTHING.
4. NOTHING (parse errors trigger `expect` at L1236, but ABI validity of the derived types is unchecked).
5. NOTHING.
6. NOTHING.
7. NOTHING.

**Tried.**
1. r2_1.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c: 155–167 of 184 lines ran, all verdicts "same"; no alias or redeclaration scenario was constructed.
2. Checked internally; no program exercised the NULL path.
3. Same programs, all "same"; no mismatched fixed/variadic boundary was tested.
4. Same programs, all "same"; no struct, hard-float, `_Complex`, or `long long` variadic arguments were passed.
5. Same programs, all "same"; no body with many identifiers, casts, line-number tokens, or struct member accesses was constructed.
6. Same programs, all "same"; no non-standard token sequence around `__builtin_va_arg_pack()` was tested.
7. Same programs, all "same"; no out-of-line clone with ABI-sensitive arguments was forced.

**Open.** The reviewer identified several paths no program targeted: alias or redeclaration naming the inline function (Path 1), loss of callee attributes such as `format(printf,…)` after cloning (Path 7 in the analysis), spliced-range mismatch with identifier-heavy bodies (Path 3), fixed/variadic boundary with unnamed parameters (Path 4), out-of-line clone with struct or hard-float arguments (Path 5), and clone emission side effects (Path 6). None were exercised. The function was reached (155–167 of 184 lines) but no path was broken and no report was produced.

## `unary_funcall_body`

- hash: 6ef60c61c4
- status: draft
- report: fnptr-named-like-libc-rewritten.md, folded-call-drops-argument-side-effects.md, format-sret-call-arguments-off-by-one.md, reverse-funcargs-complex-const-arg.md, static-fprintf-chk-rewritten-as-fwrite-by-name.md, inline-expansion-drops-volatile-parameter.md, inline-label-addr-complex-sig-not-refused.md, inline-alloca-body-in-caller-frame.md, const-eval-inline-body-addr-of-label-fails.md, inline-body-writes-ident-misses-parenthesised-write.md, stmtexpr-side-effect-lost-in-inlined-call.md, chk-call-saved-arg-temp-slot-reused.md, multi3-store-misaligned-result.md, gnu89-extern-inline-replaced-body-still-inlined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: rewrites+reports

**Says.** Parses a call's arguments for the callee at vtop and leaves its result there, as a call, a folded constant, a library rewrite or an inline expansion of the body.

**Needs.**
1. The callee is a function or a pointer to one.
2. A by-name fold or rewrite applies only to a direct call of the library function (not a variable, not a user's own function).
3. Inlining or evaluating `call_func_sym`'s body happens only when the value called is that function.
4. Truncating or NOPing argument IR removes no side effect.
5. FUNCPARAMVAL indices are 0-based source positions, the sret pointer being param 0.
6. Per-argument checks get the source position, without the sret pointer.
7. Both argument orders prepare each argument the same way.
8. An NRVO destination has the result's size and alignment, and only the call that is the whole right side takes it.
9. The callee cannot observe or keep a partial write of an NRVO destination (alias, longjmp).
10. A function pointer held in memory is loaded before the call.
11. A nested callee's static chain is set right before the call, only when a call is emitted.
12. An expansion matches the parameter count, ends recursion, and frees the body's storage on every exit.
13. An expanded parameter holds the argument converted to the parameter's type.
14. printf/fputs rewrites that change the return value run only when it is unused.
15. A char/short/_Bool result is extended as the ABI requires.
16. `saved_args` is indexed within its capacity and used only when complete.

**Checked by.**
1. 1528-1545.
2. NOTHING for a function pointer variable (new report). Static user function: 1870-1872, used at 2260 and 2503 only; NOTHING at 2345, 2407 and 2418 (static-fprintf-chk-rewritten-as-fwrite-by-name.md; `static_fputs.c` is its second way).
3. NOTHING in this function (1910 looks at the symbol only); relies on computed values carrying no `sym`.
4. 2296 (abs), 2366-2379, 2422-2435, 2902-2914. NOTHING at 2331 and 2519 (new report).
5. 1779, 2138, 2233.
6. 2020 only; NOTHING at 2012, 2038, 2180 (new report).
7. NOTHING (2186-2242; new report).
8. 1687-1690, 1631-1632; `infix.c: nrvo_rhs_is_direct_call`.
9. NOTHING.
10. 3356-3366, 3392-3402.
11. `nested.c: nested_call_begin`; 3367, 3403; undone at 2333, 2930.
12. 2767, 2877 (count); 2560, 1933 (recursion); 3264 (frame objects). VLA restore on return: not in this function.
13. 2982-2994.
14. 2408, 2419; `block.c` does not set `discarded_call_vtop` for a statement expression's statements.
15. 3506-3511.
16. 2054, 2211-2212, 2260, 2271, 2526.

**Tried.**
- 2: `fp_name.c` hit, `fp_name2.c`, `fp_local.c` o0: fnptr-named-like-libc-rewritten.md; `fp_more.c`: same. `static_fputs.c` o0 at
  every level: static-fprintf-chk-rewritten-as-fwrite-by-name.md.
- 4: `side_eval.c` hit, `side2.c`, `arg_side.c` o0: folded-call-drops-argument-side-effects.md.
- 6: `fmt_sret.c` (missing warning), `fmt_sret2.c` (false warning) o0: format-sret-call-arguments-off-by-one.md; `fmt_ctl.c` same.
- 7: `rev2.c` o0 at every level: reverse-funcargs-complex-const-arg.md; `rev2_ctl.c`, `rev1.c` same.
- 3: `ternary.c` (ternary, assignment, statement expression, _Generic, choose_expr as callee): same.
- 9: `nrvo_alias.c`, `nrvo2.c` (callee reads the destination through a pointer), `nrvo3.c` (longjmp), `nrvo_inl.c` (inline bodies reading the destination), `hf.c` (hard-float): all same. Attacked, not guarded.
- 12: `vla_inl.c` (always_inline body returning inside a VLA scope), `cleanup_inl.c`: same.
- 13: `inl_param.c` (packed 64-bit, bitfields, narrowing): same.
- 14: `stmtexpr_fmt.c`: same.
- 4, other paths: `side_str.c`, `side_noinl.c` (string builtins), `call_misc.c` (printf/fputs/sprintf arguments): same.

**Open.**
- Lines no `same` program ran (the judge lists lines only for `same`; the hit/o0 programs ran a few of them, e.g. 2277-2303 and
  2515-2519): method self argument, default and yasc arguments, fortify/objsize hooks 2014-2036, 2047, 2152-2184, 2200-2202, 2249-2254;
  `__multi3` 2312-2314; refusals of the expansion 2561-2567, 2646-2648, 2682-2717, 2746-2747, 2799-2827; guard heads 2872-2884;
  inline parameters 2977-3078 in part (K&R conversion 2989-2993, constant record 3002-3007); 3142-3144, 3192-3194, 3250-3298 in
  part; 3359-3365 (indirect call through memory); results 3448-3499 in part, 3508-3509.
- Not attacked: yasc paths (1560, 1809-1810, 2025-2032, 2743-2755), `-b` bcheck, va_arg_pack clone, `__multi3`, guard heads (2871-2886), self-recursion records (3237-3247), the -W/facts note calls (1609-1624, 3245-3260).
- Weak callee replaced in another unit versus `try_inline_const_eval`: the gate is outside this function; not checked.
- The inline-expansion policy conditions (2638-2776) were read only for correctness gates, not exercised one by one.

## `inline_sig_has_unbindable_type`

- hash: e575483380
- status: draft
- report: inline-label-addr-complex-sig-not-refused.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if the function type `ref` has a `_Complex` or `VT_VECTOR` return type or parameter, so `always_inline` token replay refuses it.

**Needs.**
1. `ref` is non-NULL.
2. Every type that token-replay parameter binding or return lowering cannot handle is covered by `VT_COMPLEX | VT_VECTOR`.
3. Every token-replay inline route (including `has_addr_of_label` and `guard_head`) checks this predicate or an equivalent signature check.

**Checked by.**
1. `call.c:2591` (`call_func_sym->type.ref && inline_sig_has_unbindable_type(...)`).
2. `call.c:622, 624-626` test `VT_COMPLEX | VT_VECTOR` on return and each `sym_first(ref)` parameter; `call.c:3033-3042` copies `VT_STRUCT` via `vstore()`.
3. NOTHING for `has_addr_of_label` at `call.c:2887` (known open report `inline-label-addr-complex-sig-not-refused.md`). `guard_head` at `call.c:2871` also skips it, though guard heads are small loop headers.

**Tried.**  `out/t01_inline_sig.c` (7/7 lines, `_Complex` and `vector_size` params/returns, `long long`, `struct`, `same`) and `out/t22_always_inline_types.c` (5/7 lines, `_BitInt`, struct wrapping `_Complex`, variadic `always_inline`, `same`).

**Open.**  Nothing beyond `inline-label-addr-complex-sig-not-refused.md`.
