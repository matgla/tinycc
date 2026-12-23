# source/frontend/gen/builtin/objsize.c

## `objsize_result`

- hash: e82805edf5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  `__builtin_object_size`'s constant answer for an `ObjInfo`: for an unknown size `-1` (type without bit 1) or `0` (with it), else the min / max of the closest (bit 0) or whole (no bit 0) object.

**Needs.**  none beyond the types (a selector over fields `objsize_info` filled).

**Checked by.**  NOTHING (not needed).

**Tried.**  out/dy-heap-mask.c, out/dy-vla-mask.c: types 0..3 on known and unknown objects, `same`.

**Open.**  nothing.

## `objsize_push_dynamic`

- hash: 5c30d31215
- status: draft
- report: dy-objsize-const-ptr-back-edge.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For `__builtin_dynamic_object_size` on an object of unknown constant size, pushes the run-time size (a VLA's size slot, or the variable an allocation's size came from, times a constant factor) and returns 1, else 0 and the caller pushes the static answer.

**Needs.**
1. (VLA) `oi->vla` is the array whose size slot is wanted and the slot still holds this array's size.
2. (VLA) the pointer is at the array's start: `off == 0`, `!off_unknown`.
3. (heap) `oi->h.nsym` is the variable whose value at the allocation was the size (recorded by `objsize_call_arg`).
4. (heap) that variable holds at the use the value it had at the allocation: no store since.
5. (heap) nobody writes the variable through its address (a store the count does not see).
6. (heap) the pointer is at the allocation's start.
7. (heap) the variable is read from its frame slot: `n->c` is that slot, at every -O.
8. (heap) the factor is 1, or a constant count (size_b / size_a) and the product is what the allocator used.
9. (heap) the type conversion to `size_t` is the one the allocator applied.

**Checked by.**
1. `objsize_info` line 672 (`oi->vla = objsize_rec.base`, OR_VLA record); `vpush_type_size` line 257 reads `type->ref->c`, the slot `objsize_ident` names. NOTHING for "still holds" beyond scoping (a VLA out of scope is UB).
2. line 757.
3. `objsize_call_end` 1674-1690 (`nsym[0]`/`nsym[1]` kept only when `b < 0x10000` / `a < 0x10000`), `objsize_call_arg` 1135-1138 (the value is the variable itself, same vreg, local or parameter, not address-taken).
4. line 768 (`f->os_stores != oi->h.nstores`), stores counted in `objsize_store` 302-306. **NOTHING for a back edge**: the count sees the text, not execution order. False for a `const` pointer (`objsize_label` 347 leaves const pointers followed): `dy-objsize-const-ptr-back-edge.md` (tcc 207 for a 7-byte object, hosts 21 / unknown).
5. line 768 (`n->a.addrtaken`) and line 1135 at the allocation.
6. line 764.
7. lines 770-775 (falls back to `VT_LOCAL` with `n->c`). NOTHING: relies on the register allocator giving every watched variable its frame slot.
8. `objsize_call_end` 1674/1684 (`factor = b` / `a`, the other argument constant) and line 1674's `b` from `arg_uconst`; lines 777-781 multiply.
9. line 761/776 `gen_cast_s(VT_SIZE_T)`; `arg_uconst` 1162-1165 shows the 32-bit truncation the allocator's `size_t` conversion does too.

**Tried.**  (4) `out/dy-const-goto.c`: unclean, hosts 21 (gcc/clang -O2) vs tcc 207 -- a bug, written up. A non-const pointer in a `for` loop (`p` declared outside) is refused (`b.c`, local probe: unknown) -- `os_usable`'s loop rule. (7) `out/dy-pressure.c`: size variables under register pressure, `long long`, `short`, `unsigned`, `calloc(n,k)`, `calloc(k,n)`, `realloc`, `same` at -O0..-Os. (8)(9) `out/dy-heap-mask.c`, `same`. (1)(2) `out/dy-vla-mask.c` (1-D, 2-D VLA, `a + 1` falls back to static), `same`. `out/dy-fortify.c` (implicit `__builtin___memcpy_chk` with a heap destination of run-time size, chk.c:166 path), `same`.

**Open.**  Whether a watched size variable can end up without a frame slot at -O2 (need 7): not forced. The record after an inlined function's own `malloc(n)`: not looked at. Dynamic answers differ between compilers by design (gcc says unknown where clang and tcc compute), so the judge cannot call this function's values right or wrong -- only the emitted code and an unsound answer count.

## `obj_fn_named`

- hash: 14067cdb7e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The `obj_fns` entry of a C library function's name, with or without the `__builtin_` prefix; NULL if there is none.
**Needs.**  none beyond the types (`name` NUL-terminated; the first-letter switch lists every entry's first letter).
**Checked by.**  NOTHING for the switch letter list against the table (not verified entry by entry; a missing letter would only drop a warning).
**Tried.**  `out/warn-calls.c` (calls to memcpy, memset, strncpy, strcpy, strncat, snprintf, sprintf, malloc, calloc, free, realloc): `same`.
**Open.**  the letter list versus `obj_fns` was not compared.

## `objsize_alloc_size_args`

- hash: 5ac519ff06
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For `-Warray-bounds=2` (ir/bounds.c): which arguments of a call of `fsym` are an allocator's size arguments (1-based, `*b` 0 for one), from the declaration's `alloc_size` attribute or the C library's allocator of that name; 0 when none.
**Needs.**
1. `fsym` names a function.
2. an explicit `alloc_size` attribute wins over the library's idea.
3. a name is read as the C library's only for a non-static, external, named function, and not under `-fno-builtin`.
4. the library entry is an allocator with a size.
**Checked by.**  1: line 862. 2: lines 864-868 return first. 3: line 869 (`VT_STATIC`, `NO_BUILTIN_ALL`, `fsym->v >= SYM_FIRST_ANOM`). 4: line 872.
**Tried.**  `out/alloc-attrs.c` (`alloc_size(1)`, `alloc_size(1, 2)` on own allocators, called and written to at their last byte): `same`. Lines 871-875 ran only if `-Warray-bounds` was on in the judge: not known.
**Open.**  whether the judge's flags enable `-Warray-bounds=2` (else the library branch did not run).

## `objsize_dealloc_arg`

- hash: 394352dbab
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For `-Wuse-after-free` (ir/bounds.c): the 1-based argument a call of `fsym` releases -- `free`, or the deallocator a `malloc(dealloc, i)` attribute names -- else 0; `realloc` is not one.
**Needs.**
1. `fsym` names a function.
2. an attribute-named deallocator is used only when it is not itself an allocator with a size or marked `malloc`.
3. the library name applies as in `objsize_alloc_size_args` need 3.
4. the entry is of the free kind.
**Checked by.**  1: line 885. 2: line 887 (`!f->alloc_size_a && !f->alloc_malloc`). 3: line 890. 4: line 893 (`OF_FREE`; the table gives `realloc` another kind -- not checked).
**Tried.**  `out/alloc-attrs.c` (`malloc(myfree, 1)` on two allocators, `myfree` calls), `out/warn-calls.c` (`free`, `free(NULL)`, `realloc`): `same`.
**Open.**  as above: whether the warning was on.

## `objsize_apply_alloc_attrs`

- hash: 46e7501f0e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Copies a declaration's `alloc_size`, `malloc` and `malloc(dealloc, i)` attributes into its facts, and tells the named deallocator which argument it releases.
**Needs.**
1. called only for a function (`s`).
2. the deallocator is already declared as a function when the allocator is; else its fact is not set.
3. `i` in range, else 1.
**Checked by.**  1: `attribute.c: attribute parsing` line 1077. 2: line 910 (tested; a later declaration of the deallocator is silently missed -- warnings only). 3: line 909.
**Tried.**  `out/alloc-attrs.c` (allocator declared before its deallocator): `same`.
**Open.**  deallocator declared after the allocator: a missed `-Wmismatched-dealloc` only, not tried.

## `oc_new`

- hash: 9a5e719c98
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  A zeroed `ObjCall`, pushed on the live list (`objsize_live`).
**Needs.**  none beyond the types (every field starts 0; `tcc_mallocz`).
**Checked by.**  NOTHING (not needed).
**Tried.**  -- (ran with the call programs above).
**Open.**  nothing.

## `oc_free`

- hash: 706b7978a2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Takes `oc` off the live list (wherever it is) and frees it.
**Needs.**  none beyond the types (not on the list: only the free happens).
**Checked by.**  NOTHING (not needed).
**Tried.**  -- (ran with the call programs above).
**Open.**  nothing.

## `objsize_calls_mark`

- hash: cc959fbd59
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The head of the live list, for a recovery point to unwind to.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING (not needed).
**Tried.**  --.
**Open.**  nothing.

## `objsize_calls_unwind`

- hash: 0213fbab26
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Frees every live call innermost first down to `mark` (all when NULL), leaving the context of one entered for an argument and dropping `objsize_cur_call` if among them.
**Needs.**
1. `mark` is a list member or NULL (else it runs to the end and stops: harmless).
2. each freed call entered a context has `in_ctx` set exactly once, so one `objsize_leave` restores the depth.
3. `objsize_cur_call` is cleared when its call goes.
**Checked by.**  1: `core/recover.c` / `core/state.c` pass the mark `objsize_calls_mark` gave. 2: `objsize_call_arg_before` line 1105 with `objsize_call_arg` line 1127. 3: line 986.
**Tried.**  NOTHING to try: an error inside an argument is a rejected program by design. Not run.
**Open.**  not run (needs a compile error inside a call argument).

## `any_check_wanted`

- hash: 47068ab138
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether any of the seven warnings `objsize.c` can raise is on.
**Needs.**  the list covers every `tcc_warn_wanted` in the checks.
**Checked by.**  compared with `check_stringop`, `check_format`, `check_alloc`, `check_dealloc`: the seven are stringop_overflow, format_overflow, format_truncation, alloc_size_larger_than, alloc_mul_overflow, free_nonheap_object, mismatched_dealloc -- all listed. NOTHING else.
**Tried.**  --.
**Open.**  nothing.

## `objsize_call_begin_named`

- hash: f6d732f789
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For a `__builtin___*_chk` call: the `ObjCall` of the plain function (`memcpy`, `strcpy`, `sprintf`, ...) so its warnings are given as a plain call would get them; NULL when no check is wanted.
**Needs.**
1. `name` is the plain function's (a table entry of a kind below `OF_ALLOC`).
2. argument numbering agrees with the caller's: the builtin's flag and size are not among them.
3. no leak: a call begun is ended or unwound.
**Checked by.**  1: line 1074 (`!fn || fn->kind >= OF_ALLOC` returns NULL). 2: `chk.c: unary_builtin_chk` line 108 passes `chk_base_name(desc->base_func)` and numbers from the plain call (its comment). 3: `objsize_call_end` (chk.c 231/481) and `objsize_calls_unwind` (`core/recover.c`).
**Tried.**  `out/dy-fortify.c` (fortify on by default, so `memcpy`/`snprintf` took this road): `same`.
**Open.**  nothing.

## `arg_wanted`

- hash: c1d919a010
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether argument `i` of a call is one the checks look into (the destination of a string function, the freed pointer, an allocator's single size when `-Walloc-mul-overflow` is on).
**Needs.**
1. agrees with `objsize_call_arg`: the same arguments are looked at with the context entered.
2. a refusal is safe (only a missed warning).
**Checked by.**  1: line 1087 / 1089 are `objsize_call_arg` 1114 / 1116; the size (1092) has no twin in the `in_ctx` block -- `objsize_call_arg` 1129-1132 reads `last_mul` outside it, which was recorded with the context on. Consistent.
**Tried.**  --.
**Open.**  nothing.

## `objsize_call_arg_before`

- hash: 90953000e8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Before argument `i` is parsed: forgets the last multiplication, and enters a fresh object context for a wanted argument.
**Needs.**  `objsize_call_arg` follows for the same `i` (else the context depth is off): the caller pairs them.
**Checked by.**  `chk.c: unary_builtin_chk` 132/142 and 193/196; `builtin/call.c` the same. On an error path `objsize_calls_unwind` line 984.
**Tried.**  --.
**Open.**  nothing.

## `objsize_call_arg`

- hash: d224c3ed6d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Takes argument `i` (on vtop) into the call record: what the destination / freed pointer points into, whether a risky multiplication is the size, which local variable an allocator's size is, and a copy of the value.
**Needs.**
1. `in_ctx` iff `arg_wanted` said so (context left once).
2. (nsym) `vtop` is the variable itself: its value, not an address, not a member.
3. (nsym) the variable can be re-read from its frame slot later.
4. (nsym) the variable is not written through its address.
5. the slot index: the size_a argument -> `nsym[0]`, size_b -> `nsym[1]` (so `calloc(k, n)` finds n).
6. a freed argument that is an allocation's direct result gets that allocation's heap.
7. `arg[i]` kept only below `OC_MAXARGS` (later readers bound by it).
**Checked by.**  1: lines 1112, 1126-1127. 2: line 1135 (`vtop->vr == n->vreg`, `!(VT_SYM)`, integer, same btype, not array / bitfield). 3: line 1138 (local, or parameter with a frame slot) -- NOTHING beyond (see `objsize_push_dynamic` need 7). 4: line 1135 (`!n->a.addrtaken`). 5: line 1139 vs `objsize_call_end` 1674 (`nsym[0]` with constant `b`), 1684 (`nsym[1]` with constant `a`): consistent. 6: lines 1120-1123 (`sv_same` with `last_alloc`). 7: lines 1142-1146; `arg_uconst` 1156, `arg_sconst` 1172, `arg_string` 1185.
**Tried.**  `out/dy-pressure.c`, `out/dy-heap-mask.c` (2)(3)(5): `same`. (6) `free(malloc(n))`-shaped calls not tried (a warning's input).
**Open.**  nothing beyond `objsize_push_dynamic`'s.

## `arg_uconst`

- hash: 4667d00e29
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether argument `i` is an integer constant, and its value as a 32-bit `size_t` (a negative signed one wraps).
**Needs.**
1. the constant's value is `sv->c.i` in the argument's type (already converted to the parameter type).
2. narrowing to 32 bits is what the target's `size_t` does.
**Checked by.**  1: `objsize_call_arg` stores `*vtop` at the point `chk.c` / `call.c` have it, before `chk_arg_conv` (the comment "as written"): for a plain call the parameter conversion is the frontend's, so the stored type is the converted one or not -- NOTHING verified. 2: lines 1162-1165; the target is 32-bit ARM.
**Tried.**  `out/warn-calls.c` (`malloc(n * m)` non-constant, `free(NULL)`): `same`. The known-size path `objsize_call_end` 1668 uses it: constant allocators not tried.
**Open.**  need 1: a constant argument narrower than `size_t` with a negative value (`malloc(-1)`): whether `c.i` is already sign-extended by the conversion.

## `arg_sconst`

- hash: ef66dac880
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether argument `i` is an integer constant, and its signed value, widened from its own type (a `*` width or precision for `fmt_min_length`).
**Needs.**  the stored type is the argument's own (a widening of a negative `int` to `size_t` parameter would read unsigned).
**Checked by.**  NOTHING (the parameter conversion question of `arg_uconst`, here with a sign).
**Tried.**  not tried: feeds a warning (`-Wformat-truncation`) only.
**Open.**  as `arg_uconst`.

## `arg_string`

- hash: 74a0717d92
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The constant string of argument `i` and its length, or NULL.
**Needs.**  none beyond the types (`try_get_constant_string` decides; NULL is safe).
**Checked by.**  NOTHING (not needed).
**Tried.**  `out/warn-calls.c` (`strcpy(e, "ab")`, `sprintf(e, "%d", k)`): `same`.
**Open.**  nothing.

## `dst_size`

- hash: 82c7edd96e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The destination's size for a check: the closest subobject's maximum at level >= 2 when `closest`, else the whole object's; 0 when unknown.
**Needs.**
1. the maximum is the right bound (the only sure overflow is over the maximum).
2. the fallback level is 2 when unset.
**Checked by.**  1: `objsize_info` 733-739 sets `max1` = the subobject's or the object's size. 2: line 1408.
**Tried.**  -- (a warning's input; ran with `out/warn-calls.c`).
**Open.**  nothing.

## `check_stringop`

- hash: 153f7c48bc
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: reports

**Says.**  `-Wstringop-overflow`: a constant length (or string, or bound) over the destination's size, per function kind; `strcpy` / `strcat` get the `strlcpy` fix-it.
**Needs.**
1. `oc->fn->len` is the argument index of the length of that kind.
2. `arg_string`'s length excludes the terminator (so `+ 1`).
3. the warning is said once per call (`overflow_seen`), and not when the fortify check said it.
**Checked by.**  1: the `obj_fns` table (not read entry by entry). 2: `try_get_constant_string` (`len` without the NUL -- as used by `fmt_min_length` 1346 too). 3: line 1422 and `objsize_call_overflow_said`.
**Tried.**  `out/warn-calls.c`: in-bounds `memcpy`, `memset`, `strncpy`, `strcpy`, `strncat`, `same`. The out-of-bounds side (a warning text) is not judged by output.
**Open.**  table entries' `len` versus the C signatures: not compared.

## `check_format`

- hash: 7753a6e866
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: reports

**Says.**  `-Wformat-overflow` for `sprintf` (the shortest output plus 1 over the destination) and `-Wformat-truncation` for `snprintf` (shortest output at least the bound; at level 1 only when the result is discarded), the latter deferred to the call's end to know whether the result is read.
**Needs.**
1. `fn->fmt`, `fn->va`, `fn->len` name the format, va_list and bound arguments of the kind.
2. `fmt_min_length`'s `out` is a true lower bound of the output.
3. `out + 1 > size` for `sprintf`: the terminator counts.
4. the deferred path runs once (`trunc_pending` then `at_end`), and only `check_format` reads `discarded` after it is set.
5. `bound` nonzero: a zero bound truncates nothing.
**Checked by.**  1: the table (not compared). 2: `fmt_min_length` (every conversion's least length; a `%n` counts 0; unknown -> returns 0) -- not re-derived. 3: line 1486. 4: lines 1476-1480 and `objsize_call_end` 1655-1660. 5: line 1496.
**Tried.**  `out/warn-calls.c` (`sprintf(e, "%d", k)`, `snprintf(d, 20, "%s-%d-%c", ...)`): `same`.
**Open.**  the table's `fmt` / `len` / `va` per kind: not compared; `fmt_min_length` belongs to another group.

## `check_alloc`

- hash: 2b6fa98731
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: reports

**Says.**  `-Walloc-size-larger-than` (a constant size, or product, over the limit) and `-Walloc-mul-overflow` (the size argument is a risky multiplication).
**Needs.**
1. `size_a` / `size_b` are the size arguments' 1-based numbers of this allocator.
2. the product `a * b` does not wrap before it is compared (`a > limit / b` guards it, but `a * b` is printed anyway).
3. `limit` nonzero: the default.
**Checked by.**  1: `objsize_call_begin` (not in this group). 2: line 1513: `a * b` is computed in the same condition; `a` and `b` are at most 32-bit so the 64-bit product is exact. 3: line 1506.
**Tried.**  `out/warn-calls.c` (`malloc(n * m)`, `calloc(n, m)`): `same`.
**Open.**  `alloc-mul-overflow-misses-module-libc.md` is the open report of this warning's path through the module libc; not re-tried.

## `strip_builtin`

- hash: 7c17139bfd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  `n` without a leading `__builtin_`.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING (not needed).
**Tried.**  --.
**Open.**  nothing.

## `dealloc_matches`

- hash: 969f23089c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether the deallocator an allocation names (`DEALLOC_FREE`, or a token) is the function of this call; the free family's allocations are released by `free`, `realloc` and `reallocarray`.
**Needs.**
1. `dealloc` is a token or `DEALLOC_FREE`; `-1` (unknown) is not passed.
2. names compare without the `__builtin_` prefix on both sides.
3. a match means "releases": `realloc` is listed only for the free family.
**Checked by.**  1: `check_dealloc` 1560 (`p->h.dealloc && != -1`). 2: line 1532 / 1535. 3: line 1533-1534.
**Tried.**  -- (a warning's input).
**Open.**  nothing.

## `check_dealloc`

- hash: 01b8ac9f98
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: reports

**Says.**  `-Wfree-nonheap-object` (a declared object, or a nonzero offset into an allocation) and `-Wmismatched-dealloc`, with a note naming the allocation.
**Needs.**
1. the first match returns (one warning per call).
2. an allocation with `h.dealloc` set is reported only against a different deallocator.
3. the note's line and token are the allocation's.
**Checked by.**  1: lines 1551, 1559. 2: line 1560 and `dealloc_matches`. 3: `objsize_call_end` 1693-1695 (`alloc_line`, `alloc_tok`), shown only when the warning was (`diag_last_shown`, 1567).
**Tried.**  `out/alloc-attrs.c`, `out/warn-calls.c` (matched deallocators): `same`.
**Open.**  nothing.

## `objsize_bound_fixit`

- hash: d93b7644d7
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: reports

**Says.**  After a diagnostic: the note "use snprintf(buf, sizeof buf, ...)" (or `strlcpy` / `strlcat` / `vsnprintf`) and, when the call is written on one line, the fix-its (the new name, `, size` after the destination); once per call.
**Needs.**
1. the destination's size is exact and nonzero (`min1 == max1`).
2. "sizeof X" is offered only when the destination is written as the name of a char array whose whole size is that size.
3. the buffers: `dst` (64) from `tcc_fixit_call`, `size` from a number, `append` ", " + size, `use` the format with a 63-byte `dst`: no overflow.
4. only after a shown diagnostic (`diag_last_shown`).
**Checked by.**  1: line 1602. 2: lines 1607-1613. 3: line 1624: `", %s"` of `size` (<= 80) into 96 -- fits; `use` 160: format ~40 + 63 + 80 = 183 > 160 **but** `snprintf` bounds it (a truncated note, no overflow). 4: line 1598.
**Tried.**  not tried (a note's text; `out/warn-calls.c` had no overflow to raise it).
**Open.**  a long destination name (> ~40 characters) truncates the note: cosmetic.

## `objsize_call_args_end`

- hash: 9bf0c5b9b7
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The arguments are parsed: reports a deprecated callee (once), then -- only for evaluated, non-speculative code -- the string, format, allocation and deallocation checks of the kind.
**Needs.**
1. a call with `dep` set gets its report before `dep` is cleared, and once.
2. no check runs on code that is not evaluated (`sizeof`, a preprocessor expression).
3. `kind` decides which checks: a call of no kind (only `dealloc_arg`) still gets `check_dealloc`.
**Checked by.**  1: lines 1633-1637. 2: line 1638 (`fe_eval_checks_wanted`, `fe_speculative`). 3: lines 1640-1649.
**Tried.**  `out/warn-calls.c`, `out/dy-fortify.c`: `same`.
**Open.**  nothing.

## `objsize_call_end`

- hash: f3904894f1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The call is done: finishes a pending truncation check, leaves a context left open, and for an allocator makes the result's heap record (a constant size, or the size variable to follow) the current object and the "last allocation" -- the facts `objsize_push_dynamic` and the warnings build on.
**Needs.**
1. `oc->fsym` is set when `kind == OF_ALLOC` (line 1694 reads it).
2. a constant size is recorded only when the product fits 32 bits and neither factor is truncated silently: `a * b` as the allocator computes it.
3. the size variable path needs `nsym[0]` / `nsym[1]` recorded by `objsize_call_arg` for the non-constant argument and the other constant.
4. `os_watch` is set on the variable before any store after the call is parsed.
5. `vtop` is the call's result (the caller's contract), with pointer type.
6. the record is not made for unevaluated code.
7. the size's truth over time (the variable not changing before a later use): left to `objsize_push_dynamic` -- and not ensured there on a back edge.
**Checked by.**  1: only `objsize_call_begin` creates `OF_ALLOC` calls and sets `fsym` (`objsize_call_begin_named` refuses `kind >= OF_ALLOC`, line 1074). 2: line 1668-1669 (`a <= 0xffffffff / b`); `arg_uconst` gives 32-bit values; `!b` short-circuits. 3: lines 1674, 1684 with `objsize_call_arg` 1139. 4: line 1678 before the call returns to the parser; the next store is after. 5: `builtin/call.c` and `chk.c: unary_builtin_chk` ("the call is done: vtop is its result"); `(VT_PTR)` at 1663. 6: line 1698 (`!NOEVAL_WANTED`) for `last_alloc`; `rec_from_alloc` only inside a context. 7: **NOTHING** on a back edge -- `dy-objsize-const-ptr-back-edge.md`.
**Tried.**  `out/dy-pressure.c` (constant and variable factors, `calloc` both ways, `realloc`, wide and narrow size variables, register pressure): `same` at every -O. (7) `out/dy-const-goto.c`: the bug.
**Open.**  an inlined function whose body holds the `malloc(n)` (the "inline expansion's result is the lvalue of its return variable" case): not looked at.

## `objsize_call_dep`

- hash: 999be38c77
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Notes that the call is of a deprecated function to report once its arguments are in.
**Needs.**  `oc` is ended or unwound (the report is taken at `objsize_call_args_end`).
**Checked by.**  `objsize_call_args_end` 1633-1637; `objsize_calls_unwind` frees the rest (a rejected program anyway).
**Tried.**  --.
**Open.**  nothing.

## `objsize_call_overflow_said`

- hash: ee7f54b58c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks the call: its fortify check already reported the sure overflow, so `check_stringop` keeps silent.
**Needs.**  called before `objsize_call_args_end` runs the checks.
**Checked by.**  `builtin/call.c` line 2164 precedes 2166.
**Tried.**  --.
**Open.**  nothing.

## `is_digit_c`

- hash: 41c1a536c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for an ASCII digit; "no" is always safe (only the printf-format scanner calls it).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  d1.c (verifier: `sprintf(buf, "%05d", x)` into char[4], -Wformat-overflow): same, 2 of 2 lines.

**Open.**  nothing

## `sv_same`

- hash: 1a4353e97c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says two SValues name the same value: equal r, vr, c.i and sym.

**Needs.**
1. Same r/vr/c.i/sym means the same runtime value (not a reused frame slot or vreg).
2. type is not compared: both are pointers at every call site.

**Checked by.**
1. NOTHING for slot/vreg reuse; callers clear last_alloc/last_cond only when a store consumes them (objsize_store 319-322).
2. objsize_value_heap 185 checks VT_PTR for sv only, not for the snapshot.

**Tried.**  c1.c: a stale last_cond from `h->p = a` in one block, then `(char*)b` in a later block of the same frame offset: the warning on memset(q,2,20) was still given (different sym).

**Open.**  Stale last_alloc from a discarded malloc() result and a later same-form value: not reproduced (a2.c was unclean under ASan, no valid program).

## `objsize_rec_is`

- hash: d152f6cf6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether SV is the value the open record describes: record on and sv_same to its snapshot.

**Needs.**
1. The record is only on inside objsize_enter..leave.
2. The snapshot equals vtop at the time of rec_snap and nothing has replaced it by an equal-looking value.

**Checked by.**
1. objsize_enter 102 turns it off; objsize_leave restores.
2. NOTHING beyond sv_same.

**Tried.**  Same probes as sv_same; no break.

**Open.**  Callers in objsize_member_begin/binop (lines 407, 506) not read.

## `rec_snap`

- hash: 4eeb12e75b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores a copy of vtop as the record's snapshot.

**Needs.**
1. vtop is the value the record just described.

**Checked by.**
1. Callers (rec_from_alloc, line 365 VLA, DECL path) call it right after setting the record.

**Tried.**  nothing run; plain copy.

**Open.**  nothing

## `objsize_enter`

- hash: 0b690a241e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Saves the record, turns it off and raises the context depth.

**Needs.**
1. Every enter is paired with one leave on all paths.
2. Saved record is restored unchanged.

**Checked by.**
1. chk.c 134/139 and 502/510, infix.c 613/615, initializer.c 324/325: straight-line pairs. A longjmp-style error exit is not a concern (compile error).
2. objsize_leave 109.

**Tried.**  b1.c, c1.c exercised enter/leave in assignments.

**Open.**  Early return between enter and leave in chk.c 502-510 not checked.

## `objsize_leave`

- hash: eec7dd28d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lowers the context depth and restores the saved record.

**Needs.**
1. Paired with objsize_enter.

**Checked by.**
1. Callers listed on objsize_enter.

**Tried.**  as above

**Open.**  nothing

## `os_local_ptr`

- hash: 6bec0d037d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether S is a plain local pointer variable (not field, struct tag, anonymous, array or VLA) that stores may be tracked for.

**Needs.**
1. "No" is safe: the store is then ignored and the variable stays unknown, unless the store is dropped without marking it possibly_written.

**Checked by.**
1. objsize_store 298-308: a non-tracked destination returns without possibly_written, but os_usable only trusts a variable with os_state 1, which only a tracked store sets; a non-tracked store to a tracked variable cannot occur.

**Tried.**  c1.c with a store through h->p: no effect on locals.

**Open.**  Stores to the variable through an alias are s->a.addrtaken / possibly_written, set elsewhere.

## `os_usable`

- hash: 5ea5a18b22
- status: draft
- report: dy-objsize-const-ptr-back-edge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether the recorded heap fact of local pointer S may be used at a read now.

**Needs.**
1. At least one store seen, none unfollowable (possibly_written), address not taken.
2. No store can run after the read on a path that reaches it: no back edge to before a later store (loop, goto).
3. In a loop header the fact is not used.

**Checked by.**
1. line 140.
2. 142-146: const needs no check; loops handled by loop_scope/block_declared_in_loop; a backward goto outside a loop construct is NOTHING (reported for const pointers in dy-objsize-const-ptr-back-edge.md; non-const pointer goto loop covered by 146 only through loop_scope).
3. 144.

**Tried.**  b1.c: goto back edge, non-const p, p=malloc(10) then p=malloc(100), memset 100 after the jump: no false warning because free(p) already set possibly_written (the second store never ran heap_merge). A variant without free was not tried.

**Open.**  A goto-back-edge program with no free() between the stores for the static warning is not run (budget).

## `heap_merge`

- hash: a607ca74ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges heap fact B into A: widened size range, deallocator kind and tokens; drops the dynamic size symbol.

**Needs.**
1. Result range covers both arms; unknown if either is.
2. A null arm (dealloc 0, known 0) never narrows or poisons the other.
3. Two different deallocators give -1.

**Checked by.**
1. 151-159.
2. 160-161: a is null, takes b; b null with a set: untouched. A null arm makes known 0, so the size is lost, which is safe.
3. 162-163.

**Tried.**  Sonnet: read only (a1 unclean, b1 did not reach it). d1.c (verifier: `c ? malloc(10) : malloc(20)` then memset 30, through objsize_cond_result): same, 12 of 16 lines (not 154, 159-163), warning said at every level.

**Open.**  a1.c (hosts disagree, ASan-clang prints 0) so no judged run of cond merging.

## `objsize_value_heap`

- hash: 1f1130fdf1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills H with what pointer value SV points into (allocation, cond, null, decl) and returns 1, else 0.

**Needs.**
1. SV is the value that last_alloc/last_cond/info describe (identity).
2. An offset makes the deallocator -1 and drops nsym.
3. A negative or unknown offset does not claim a size.
4. Null yields no size, any deallocator.

**Checked by.**
1. sv_same (NOTHING for stale records).
2. 210-211.
3. objsize_info rem(): offset <0 or > size gives 0, off_unknown gives min 0.
4. 197-200.

**Tried.**  c1.c, b1.c ran lines 197-222 partially; no wrong warning.

**Open.**  OI_HEAP with known=0 yet lo/hi set from min0/max0 (0): known flag guards use.

## `objsize_rhs_begin`

- hash: 129b559985
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Enters an objsize context for the right-hand side of a pointer store.

**Needs.**
1. Matched by objsize_rhs_end.

**Checked by.**
1. infix.c 613-615, initializer.c 324-325.

**Tried.**  none beyond enter

**Open.**  nothing

## `objsize_rhs_end`

- hash: e26073503d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Publishes the RHS value as last_cond and leaves the context.

**Needs.**
1. last_cond now describes only vtop.
2. It is consumed by the store or harmlessly stale.

**Checked by.**
1. 237-239.
2. objsize_store clears it only when src matches; with a non-tracked destination (h->p = a) it stays on: NOTHING.

**Tried.**  c1.c: stale last_cond after h->p = a, then another object at the same frame offset: still the correct warning (sym differs).

**Open.**  A same-sym stale match not constructed.

## `objsize_alloca_result`

- hash: 48c50bf1c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the size (constant or unknown) of the alloca result vtop as last_alloc and, in a context, as the record.

**Needs.**
1. A non-negative 32-bit constant size is known, anything else unknown.
2. alloca's result is never freed by free (dealloc -1).
3. Records only when code is evaluated.

**Checked by.**
1. 252-257.
2. 258-259.
3. 262.

**Tried.**  Sonnet: not run. d1.c (verifier: `__builtin_alloca(8)` then memset 16): same, 15 of 15 lines, the overflow warning said at every level.

**Open.**  Stale last_alloc when the alloca slot value is later reused by another expression: not tried.

## `objsize_cond_result`

- hash: 664cac53c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the merged size fact of both arms of the conditional on vtop.

**Needs.**
1. Both arms known (caller guard cond.c 399).
2. Merge via heap_merge.

**Checked by.**
1. cond.c 399.
2. 276.

**Tried.**  Sonnet: a1.c/a2.c were unclean (host disagreement or ASan), so never judged; function did not run in c1.c/b1.c. d1.c (verifier: `c ? malloc(10) : malloc(20)`, memset 30): same, 6 of 7 lines (not 274), 'region of size 20' warning at every level.

**Open.**  Arms with offsets, null arms: open.

## `objsize_store`

- hash: b4cb6b25c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  On a store to a tracked local pointer records/merges the heap fact of the stored value, or marks the variable possibly_written when it is not followable.

**Needs.**
1. The destination is the variable itself (not a deref or a field).
2. An unfollowable source marks possibly_written.
3. The first store sets, later stores merge; no store goes unseen (compound assign, ++, via other function).
4. The consumed last_alloc/last_cond is switched off.

**Checked by.**
1. 289-299 (vreg lookup in local_stack for initializers).
2. 314-318.
3. 310-311 (possibly_written stays sticky); stores that skip this function (p++, p+=n) are not shown here: the caller vstore.c is outside the group.
4. 319-322.

**Tried.**  b1.c: stores with free() between them; the second store is dropped by possibly_written (line 311), so no merge needed.

**Open.**  p+=k, p++ paths into objsize_store not run.

## `objsize_chk_overflow`

- hash: 51e96c5ff3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits -Wstringop-overflow once per call unless the call already said it.
**Needs.**  none beyond the types
**Checked by.**  trivial (line 1728-1730 guard)
**Tried.**  out/p5.c (verifier, __builtin___memcpy_chk of 8 into char[4]): same; the call returns at 1729 (oc->overflow_seen already set; the expected warning still came), 1730-1731 not reached.
**Open.**  nothing

## `ab_int_local`

- hash: 0fc9778b31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when sv is a plain load of a non-address-taken integer local that has its own vreg.
**Needs.**  none beyond the types (a "no" is safe; a "yes" is only used with the checks of the callers)
**Checked by.**  line 1794-1796
**Tried.**  nothing
**Open.**  addrtaken is not tested here; objsize_for_end tests it.

## `ab_const`

- hash: 04db17c415
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives the value of a plain integer constant below 2^63.
**Needs.**  none beyond the types
**Checked by.**  1802, 1805
**Tried.**  nothing
**Open.**  The value is not reduced to any destination type (see objsize_for_phase).

## `objsize_for_begin`

- hash: cc62a59636
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a new watched-loop record when -Warray-bounds is wanted and the code is evaluated.
**Needs.**  none beyond the types
**Checked by.**  1811
**Tried.**  nothing
**Open.**  nothing

## `objsize_for_phase`

- hash: d61942b7c8
- status: draft
- report: objsize-for-max-ignores-narrow-counter-type.md, objsize-branch-ignores-for-step-phase.md, objsize-for-nested-noeval-pops-outer-loop.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Advances the top watched `for` loop (`ab_top`) to `phase` (`AB_COND`, `AB_STEP`, `AB_BODY`), validating the loop's constant start, upper bound `l->max`, and step so `l->ok` holds only when every iteration up to `l->max` runs.

**Needs.**
1. `ab_top` belongs to the current `for` statement (every `block.c` `for` header balances `objsize_for_begin` and `objsize_for_end`).
2. `l->cmp_res` is still the top-level condition expression (not negated by `!` or wrapped by `&&`/`||` with an unchanged `SValue` key).
3. `l->max` fits in `l->isym->type.t` (not exceeding narrow unsigned/signed or `_BitInt` maximums) and `n - 1` at line 1879 does not signed-overflow `long long` (`n == LLONG_MIN`).
4. `l->step_ok` is only true if the step executes unconditionally (no branches in `AB_STEP`).
5. `c0` is computed in `l->isym->type.t` (`ab_in_type`) and compared with the same signedness as `gen_op_impl` (`ab_cmp_unsigned`).

**Checked by.**
1. NOTHING (`objsize_for_begin` returns early on `NOEVAL_WANTED` / `!tcc_warn_wanted`, while `block.c` still runs `objsize_for_phase`/`objsize_for_end` on the outer loop -> `objsize-for-nested-noeval-pops-outer-loop.md`).
2. Line 1866 (`sv_same(vtop, &l->cmp_res)`); `gen_test_zero` flips `cmp_op` (in `sym` union) and `gvtst_set` updates `jtrue`/`jfalse` (in `c.i` union), so `sv_same` rejects them (`t02_not_and_cond.c`).
3. NOTHING (line 1894 checks only `l->max > 0x7fffffff`, not `l->isym->type.t`'s max -> `objsize-for-max-ignores-narrow-counter-type.md`; line 1879 `n - 1` has no `LLONG_MIN` guard).
4. NOTHING (`objsize_branch` line 1931 ignores `l->phase == AB_STEP` -> `objsize-branch-ignores-for-step-phase.md`).
5. Line 1893 (`ab_in_type`) and line 1895 (`ab_cmp_unsigned`), both missing `_BitInt` handling (covered by their own reports).

**Tried.**  `t01_base.c`, `t02_not_and_cond.c`, `t08_cov_misc.c`, `t12_cov_ll.c` (38 of 39 lines covered; only defensive `!objsize_ab_watch || !l` at line 1859 unreached because `block.c` guards callers on `objsize_ab_watch`). `t06_narrow_wrap.c` (`o0`), `t09_step_branch.c` (`o0`), `t13_nested_sizeof_miss.c` (`o0`).

**Open.**  `n == LLONG_MIN` at line 1879 (`l->max = n - 1` signed overflow UB in the compiler) was identified by inspection and not run under an ASan/UBSan-instrumented `armv8m-tcc`.

## `objsize_for_end`

- hash: 422e415daa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits the pending subscript warnings when the loop is ok, i never stored in the body, not address-taken; pops the record.
**Needs.**
1. i not modified in the body (nstores, addrtaken)
2. the recorded subscripts are on a reached last trip (branchy, depth)
**Checked by.**
1. 1876
2. objsize_ab_subscript_begin 1994
**Tried.**  nothing beyond the programs of objsize_for_phase.
**Open.**  a call that never returns before the subscript is not treated as a branch (same as gcc's heuristic).

## `objsize_branch`

- hash: b36fc5b6e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every watched loop in body phase at the same inline depth as branchy.
**Needs.**  none beyond the types
**Checked by.**  1895
**Tried.**  out/p5.c (verifier: if/break in a watched body): same, all lines ran.
**Open.**  nothing

## `objsize_branch_stmt`

- hash: 3552d9b5f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls objsize_branch for the control statements.
**Needs.**  none beyond the types
**Checked by.**  1901-1902
**Tried.**  out/p5.c (verifier): same, all lines ran.
**Open.**  nothing

## `objsize_ab_op_begin`

- hash: 4b7065807e
- status: draft
- report: objsize-ab-op-recursive-gen-op-clobbers-pending.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Captures the operands and result of comparison ops in `AB_COND` (`l->cmp_*`) and `+` ops (`ab_add`) across `gen_op_impl()`.

**Needs.**
1. `gen_op_impl()` does not clobber the outer call's `pending_op`, `a`, `b`, `inc_vr` via recursive `gen_op()` calls.
2. Unevaluated (`nocode_wanted`) expressions do not pollute `l->cmp_*` or `ab_add`.

**Checked by.**
1. NOTHING (uses a single `static` state -> `objsize-ab-op-recursive-gen-op-clobbers-pending.md`).
2. NOTHING (no `nocode_wanted` guard at line 1948; `0 && ...` leaves `VT_CONST` on `vtop` for `cmp_res`, and `ab_add` is reset at phase transitions).

**Tried.**  `t01_base.c`, `t08_cov_misc.c` (18 of 19 lines covered; only line 1949 `!l` unreached when `objsize_ab_watch` is balanced). `t14_bitint_op_clobber.c` (`o0`: `signed _BitInt(12)` cast in `TOK_LE` calls `gen_op(TOK_SHL)` and drops `cmp_res`).

**Open.**  Nothing.

## `objsize_ab_store`

- hash: bc32eaec95
- status: draft
- report: objsize-ab-store-ignores-cond-phase.md, objsize-ab-store-records-nocode-wanted-stores.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records constant initializers in `AB_INIT`, checks for a single `+ 1` increment in `AB_STEP`, and counts body stores to `l->ivr` in `AB_BODY` for watched loops.

**Needs.**
1. Only executed stores (`!nocode_wanted`) are recorded.
2. Stores to the loop variable in `AB_COND` are also tracked/invalidated, not silently ignored.
3. For nested loops, `AB_BODY` stores to an outer loop's `ivr` still increment `l->nstores`.

**Checked by.**
1. NOTHING (no `nocode_wanted` check -> `objsize-ab-store-records-nocode-wanted-stores.md`).
2. NOTHING (`AB_COND` is skipped -> `objsize-ab-store-ignores-cond-phase.md`).
3. Lines 1980, 1982, 1996, 2011 (`l == ab_top` guards `AB_INIT`/`AB_STEP`, while `AB_BODY` runs for any enclosing `l`).

**Tried.**  `t08_cov_misc.c` (26 of 26 lines covered, `same`). `t03_cond_store.c` (`o0`), `t15_step_nocode.c` (`o0`), `t16_warray_bounds_2.c` (`o0`), `t18_lvl2_fp.c` (`o0`).

**Open.**  Nothing.

## `objsize_ab_subscript_begin`

- hash: 3b979467aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If base[idx] is a fixed array indexed by i (+const) in an ok, non-branchy loop body at the same inline depth, fills ix and returns whether max+k >= n.
**Needs.**
1. array of known size, not flexible/VLA/union member
2. idx is i or i + const
3. the loop is ok and no branch so far
**Checked by.**  1978-1980; 1982-1991; 1994
**Tried.**  nothing beyond the programs; its false warnings come from the loop fields (see objsize_for_phase, objsize_ab_store).
**Open.**  `i + k` is taken in mathematical value, not in i's type.

## `objsize_ab_subscript_end`

- hash: c0aa6f143e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Queues the pending warning on the loop unless it was &a[n] alone, the loop is still open, and fewer than 4 queued.
**Needs.**
1. the loop is still on the stack
2. one-past address only when the idx == n
**Checked by.**
1. 2016-2018
2. 2014
**Tried.**  nothing
**Open.**  more than 4 pending are dropped (only missed warnings).

## `objsize_addr_taken`

- hash: b20b7dfca6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Marks a tracked local pointer variable `s` as `possibly_written = 1` when its address is taken outside an unevaluated operand (`!NOEVAL_WANTED`).

**Needs.**
1. Every `&v` on a tracked local pointer variable calls `objsize_addr_taken(v->sym)`.
2. `os_local_ptr(s)` matches the exact set of variables tracked by `objsize_store` and `objsize_ident`.
3. Unevaluated operands (`sizeof(&p)`) do not poison `s`.

**Checked by.**
1. `expr/unary.c:135-137` calls `objsize_addr_taken(vtop->sym)` when `VT_LVAL`, `VT_LOCAL`, `VT_PTR`.
2. `objsize.c:336` uses `os_local_ptr(s)`, matching `objsize_store` (`objsize.c:298`) and `objsize_ident` (`objsize.c:368`).
3. `objsize.c:336` checks `!NOEVAL_WANTED`.

**Tried.**  `out/t10_objsize.c` (4/4 lines, `__builtin_object_size` after `&q` passed to helper, `same`).

**Open.**  nothing.

## `objsize_label`

- hash: 6fc7e51181
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  On a goto label, marks every non-const local pointer possibly_written.

**Needs.**
1. all local pointer variables, also those declared in enclosing scopes, are covered
2. a label inside a not-run context does not matter (only conservative)

**Checked by.**
1: loop over local_stack at line 346-348.
2: safe direction.

**Tried.**  Back-edge case is the open report dy-objsize-const-ptr-back-edge.md (const pointers skipped at line 347); not reproduced. out/t7.c (Opus; a malloc pointer advanced in a goto loop): same.

**Open.**  Pointer variables declared after the label are not marked; they cannot be carried by the jump.

## `objsize_ident`

- hash: 9b71b0788b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Starts an ObjRec for a pushed identifier: VLA, declared object, or followed heap pointer.

**Needs.**
1. a followed pointer has os_state 1, was not written, not address-taken, and is not changed in a loop
2. a function, field, tag is not recorded
3. form ADDR for pointer params and scalars, VAL for arrays

**Checked by.**
1: os_usable lines 140-146 (caller, with objsize_addr_taken).
2: line 372-375.
3: line 380.

**Tried.**  Condition 1 depends on addrtaken being set; the t5 hit (vla-sizeof-addr-taken-lost.md) turned out to be dead_var_store, not a lost addrtaken mark.

**Open.**  Static/global pointers are not followed (os_local_ptr), not examined further.

## `objsize_param`

- hash: af9cae8164
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records an inline-evaluation parameter as unknown (param=1, form VAL).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/t8.c (Opus): two inline bodies whose __builtin_object_size argument names a parameter, called with constant arguments at -O1: same, but this function did not run (try_inline_const_eval did not replay the bodies). Rework (Opus, 2026-12-10): out/t9.c ran 7 of 7 lines: the right-hand side of a local pointer's initializer and assignment (`char *q = pick(buf)`, `q = pick(buf)`; objsize_rhs_begin from initializer.c:323 / infix.c:613) is parsed in an objsize context with code on, so try_inline_const_eval (call.c:2308, -O1 up) replays `static inline char *pick(char *p) { return p + 2; }` and primary.c:2054 calls it for `p`; the program prints whether each size is -1 or the exact one (clang -O0 says -1, gcc/clang -O2 8 and 4): same at every level. t8.c had missed it because __builtin_object_size's own argument is parsed with nocode_wanted, which stops try_inline_const_eval.

**Open.**  nothing

## `objsize_member_begin`

- hash: ea4b122a2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Saves the record and switches it off while `.`/`->` is parsed; returns whether vtop was the followed value.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `objsize_member_end`

- hash: 915c530d16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the record for a member: keeps the base (with offset) only when the base form matches `.` or `->`, otherwise a subobject-only record.

**Needs.**
1. for `.` the base must be the object itself (ADDR), for `->` the pointer value (VAL)
2. sub_size of a flexible or VLA member is marked flexible
3. offset advanced by cumofs

**Checked by.**
1: line 419.
2: line 426-428.
3: line 422.

**Tried.**  Not attacked directly: judged programs with members were flaky between hosts (t2: hosts disagree on object_size type 1). out/t7.c (Opus; `s.b`, `&s.a[2]`, `ps->b`, `s.q`, `t.pp[1]`, printed as `>=` the true size): same, all lines ran.

**Open.**  Nested anonymous members and bitfields not examined.

## `objsize_after_indir`

- hash: 9d81f5522d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  After `*`, a VAL-form record becomes ADDR; any other form is switched off.

**Needs.**
1. a pointer loaded from inside the object is not followed

**Checked by.**
1: line 438-441.

**Tried.**  nothing

**Open.**  Not attacked.

## `objsize_after_addr`

- hash: 62d6ea12ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  After `&`, an ADDR-form record (or an array/function) becomes VAL; otherwise off.

**Needs.**
1. `&p` of a followed pointer variable is not the object

**Checked by.**
1: line 450-453.

**Tried.**  t1/t4/t5 ran it (4 of 6 lines); fine.

**Open.**  Lines 455-456 not reached in my programs.

## `rec_from_alloc`

- hash: f727e395da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Starts a heap record from an allocation result.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `int_bound`

- hash: 6a4d9cc5e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns an upper bound for an integer operand, used to decide if a multiplication may overflow 32 bits.

**Needs.**
1. bound covers every value, including negative ones (as magnitude)
2. bits >= 32 gives no bound

**Checked by.**
1: svalue_get_conservative_max_u64 (other file) or the type width, lines 476-481.
2: line 479.

**Tried.**  Only a warning input (risky flag); not attacked.

**Open.**  Signed types: bound (1<<bits)-1 vs magnitude 1<<(bits-1) fine.

## `objsize_op_begin`

- hash: 940fa6aeea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pre-hook of a binary op: flags risky multiplications; for pointer +/- integer computes the offset delta or marks it unknown.

**Needs.**
1. only pointer +/- integer with a followed record is tracked
2. element size is known and positive for a constant delta
3. a delta of an unsigned 64-bit constant is unknown

**Checked by.**
1: line 510-517.
2: line 524-526.
3: line 529-531 (big).

**Tried.**  Not attacked beyond t-programs (9 of 36 lines).

**Open.**  k*esz overflow of int64 and delta type width not examined.

## `objsize_op_end`

- hash: 52697cb85d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Post-hook: remembers the last multiplication, or applies the delta to the record and snapshots.

**Needs.**
1. delta is added to off and sub_off consistently
2. unknown flag is sticky

**Checked by.**
1: lines 552-555.

**Tried.**  nothing

**Open.**  Not attacked.

## `ptr_slot_at`

- hash: 2bf2a39d19
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a type holds a pointer at a given byte offset (recursive over arrays and structs).

**Needs.**
1. array element size > 0
2. unions: members all at offset 0 are scanned (any match)
3. bitfields skipped

**Checked by.**
1: line 569.
2: loop 576-584 (all fields).
3: line 579.

**Tried.**  out/t7.c (Opus; object size of a pointer member and of a pointer array element of a local struct): same.

**Open.**  Zero-size/flexible trailing array returns 0.

## `local_at`

- hash: c3b6e10703
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the local whose frame range contains an offset.

**Needs.**
1. only sized frame objects match
2. scalars placed in registers are skipped

**Checked by.**
1: line 603.
2: line 600.

**Tried.**  Not attacked.

**Open.**  Overlapping (reused) frame slots of out-of-scope locals not examined: local_stack holds only live ones.

## `rem`

- hash: cf2210a0a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Size minus offset, 0 when the offset is outside [0,size].

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `fmt_min_length`

- hash: 4ee168b498
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the shortest output (bytes, no NUL) that printf format FMT can produce with the call's constant
arguments, for -Wformat-overflow / -Wformat-truncation; 0 when it cannot say.

**Needs.**
1. Every conversion's minimum is a lower bound of what the C library prints (never more).
2. A constant argument is read as the conversion reads it (length modifier, signedness, promotion).
3. `*` width/precision consume an argument; a negative `*` width means `-`, a negative `*` precision means none.
4. Unknown pieces (va_list, `%n$`, unknown conversion, huge width) give 0 or the smallest output.
5. `%s` with an unknown string gives 0 (or the width); with a known one min(prec, strlen).
6. No overflow of n (each piece <= 4096 plus text).

**Checked by.**
1. 1327-1333, 1338, 1345-1349, 1371-1375, 1383, 1387, 1391.
2. 1306-1318 (lm 1/2 narrow, 4 keeps 64 bits, else 32-bit), arg_sconst 1175-1179.
3. 1237-1243, 1252-1259.
4. 1216-1221, 1265-1266, 1278-1279, 1393-1394, va checks 1241/1257/1302/1344/1360.
5. 1341-1351.
6. 1265 and the `len < 0` test at 1396.

**Tried.**  a1.c: `%d`/`%u`/`%x`/`%*d`/`%ld` with narrowed constants (`(signed char)255`, `(short)65535`, `(_Bool)5`,
`(unsigned char)511`, `(int8_t)-1`) into exact-size buffers: same (no false warning, every level).

**Open.**  Only the integer path ran (55 of 149 lines): `%s`, `%c`, floating, `%p`/`%a`, `%n`, `%m`, flags, precision,
`%%` and `%1$d` were not run. `%lc`/`%ls` (lm with `c`/`s`) not tried.

## `objsize_info`

- hash: 9b5c86779a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Describes the object an address value points into for __builtin_object_size, fortify checks and the deallocation checks: heap (a followed allocation), a declared object (local, global, VLA) or unknown, with the whole-object (type 0/2) and closest-subobject (type 1/3) remaining sizes, exact or a range.

**Needs.**
1. A value the address record does not describe (another expression, a parameter's pointee) is unknown, never a guessed object.
2. The offset from the object's start is right, including a constant folded into a global's symbol offset after the record was made.
3. The remaining size is size - offset, 0 past the end or before the start.
4. An unknown offset gives max = the whole size and min = 0.
5. A pointer variable's value (local or loaded from the frame) is not taken for the frame slot that holds it.
6. A global with no type size (an incomplete `extern char a[]` defined later) takes its ELF size; a function symbol is never an object.
7. The closest subobject is the record's member (not a flexible array member), else the array value itself, else the whole object.
8. A VLA is known as an object but not sized here.

**Checked by.**
1. 618 (objsize_rec_is + form), 621-622 (param).
2. 645-651; 702 (local: off - s->c); 715.
3. 611-614 rem, used at 633-634, 664, 704, 717, 724.
4. 633-634, 664-665, 724-725.
5. 682-684, 693-696.
6. 652-656, 711.
7. 721-739 (721 excludes sub_flex).
8. 668-675 (no known0).

**Tried.**
- out/b2.c: locals, arrays, struct members, &x, cast offsets, globals and a static, types 0 and 1: same, 43 of 87 lines.
- out/a1.c, b1.c, c2.c: the hosts disagree (gcc and clang give different __builtin_object_size answers for members, pointers and flexible arrays), no verdict. out/c1.c: rejected (clang refuses an alias with a size of its own).

**Open.**  Weak: the heap (622-634), late-offset (646-650), ELF-size (654-655), VLA (670-674) and frame-pointer (677-704) branches did not run in a judged program; the hosts' own disagreement on types 1/3 leaves little a judge can decide. Card written in verification (the Sonnet session stopped at its spend limit).

## `objsize_call_begin`

- hash: c5141891a5
- status: draft
- report: alloc-mul-overflow-misses-module-libc.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Creates an `ObjCall` descriptor for a direct call to `fsym` when `fsym` is a known alloc/dealloc/string/format library function or carries alloc/dealloc attributes or a pending deprecated warning.

**Needs.**
1. `fsym` is a non-NULL `VT_FUNC` symbol and `reverse_funcargs` is off.
2. Static functions and `-fno-builtin` (`NO_BUILTIN_ALL`) do not match by-name library entries `obj_fn_named(name)`.
3. Attribute facts (`alloc_size`, `malloc`, `dealloc`) and `obj_fn_named` entries merge cleanly without losing `dealloc_tok` or `kind`.
4. `fsym->asm_label` / yasc module libc imports are handled consistently.

**Checked by.**
1. `objsize.c:1009-1010`.
2. `objsize.c:1018` checks `!(fsym->type.t & VT_STATIC) && !(tcc_state->no_builtin_funcs & NO_BUILTIN_ALL)`.
3. `objsize.c:1034-1061`.
4. NOTHING for yasc module libc (open report `alloc-mul-overflow-misses-module-libc.md`) or `fsym->asm_label`.

**Tried.**  `out/t17_objsize_alloc.c` (42/45 lines, `alloc_size(1, 2)` + `malloc(my_free, 1)`, `same`), `out/t18_objsize_diag.c` (39/45 lines, `-Wstringop-overflow`, `-Wfree-nonheap-object`, `-Wmismatched-dealloc`, `same`), `out/t19_objsize_rev.c` (line 1010 `-freverse-funcargs`, `same`), `out/t24_objsize_static.c` (static `malloc_user`, `same`). Note: `t17_objsize_alloc.c` with two runtime size args initially printed `-1` vs host `28` (a known scope limit of `objsize_call_end`, not `objsize_call_begin`).

**Open.**  Line 1030 (`dep_line` deprecated `sprintf` path) not run; `asm_label` on `malloc`/`free` not tested.

## `ab_in_type`

- hash: 2cfa7c4108
- status: draft
- report: ab-in-type-ignores-bitint-width.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `v` converted to the value range of integer type `t` (masked and, for signed types, sign-extended).

**Needs.**
1. `t` has an integer basic type (`VT_BYTE`, `VT_SHORT`, `VT_INT`, `VT_LLONG`).
2. `bits` matches the actual value width of `t` (including `IS_BITINT(t)` widths, not just the storage container `bt`).
3. Shift `1LL << bits` and `bits - 1` stay defined for `bits < 64` (8, 16, 32).

**Checked by.**
1. `objsize_for_phase` via `ab_int_local` (`VT_BOOL` excluded at line 1891, bitfields excluded at line 1797).
2. NOTHING (only checks `bt`, missing `IS_BITINT(t)` -> `ab-in-type-ignores-bitint-width.md`).
3. Line 1814 returns early for `bits == 64`; `bits` is otherwise 8, 16, or 32.

**Tried.**  `t01_base.c` (`same`), `t12_cov_ll.c` (`same`, covers line 1815), `t04_narrow_bitint.c` (`o0`: `unsigned _BitInt(4) i = 20` misses out-of-bounds warning).

**Open.**  Nothing.

## `ab_cmp_unsigned`

- hash: adda13584d
- status: draft
- report: ab-cmp-unsigned-ignores-bitint-rank.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns nonzero iff the C usual arithmetic conversions of integer comparison operands `a` and `b` yield an unsigned comparison.

**Needs.**
1. Both `a` and `b` are integer types without `VT_BITFIELD`.
2. Rank and signedness follow C usual arithmetic conversions (`compare.c:combine_types`), including `IS_BITINT` width ranking and 32-bit `long` vs 64-bit `long long` on ARMv8-M.

**Checked by.**
1. `objsize_for_phase` lines 1868-1870 (`ab_int_local` and `ab_const` guarantee integer non-bitfield operands).
2. NOTHING (`IS_BITINT` width/rank ignored -> `ab-cmp-unsigned-ignores-bitint-rank.md`; standard integer widths match 32-bit ARM).

**Tried.**  `t01_base.c` (`same`), `t12_cov_ll.c` (`same`, covers line 1829), `t07_bitint_cmp.c` (`o0`: `int` vs `unsigned _BitInt(20)` misclassified as unsigned, missing warning).

**Open.**  Nothing.

## `objsize_ab_inc`

- hash: 67800ebfb2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records `lv->vr` in `ab_inc_vr` (or `-1`) right before `inc()` executes `gen_op('+')` for a postfix `++`/`--`.

**Needs.**  None beyond the types (`ab_int_local(lv)` guards `lv->vr`, and `objsize_ab_op` resets `ab_inc_vr = -1`).

**Checked by.**  Line 1836 (`ab_int_local(lv)`), `op.c:934` -> `objsize_ab_op` line 1959.

**Tried.**  `t01_base.c`, `t08_cov_misc.c` (3 of 3 lines covered, `same`).

**Open.**  Nothing.
