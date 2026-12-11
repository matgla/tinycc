# source/frontend/gen/builtin/overflow.c

## `unary_builtin_overflow`

- hash: d8b45a8499
- status: draft
- report: ovf-exact-narrow-signed-result-undefined.md, ovf-64bit-operand-reread-after-store-through-result.md, ovf-bool-operand-unsigned-64bit-product-flag-lost.md, lexpand-coalesce-destroys-shared-vreg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Emits the code of the `__builtin_*_overflow[_p]` builtins: stores the wrapped result (not for `_p`) and leaves the overflow flag.

**Needs.**
1. Operands are integers and the third argument is a pointer to a writable, non-bool, non-enum integer.
2. Typed builtins convert both operands to the result type.
3. Both operand values are read before the store, which may overwrite either of them.
4. A signed operand into an unsigned 64-bit product is multiplied as signed, or takes the exact path.
5. A path is taken only if the operand widths and signedness fit its arithmetic (64-bit operand into a narrow result, mixed signedness into a 64-bit one).
6. In the widen-and-compare paths the true value cannot wrap back into the result's range.
7. The stored value and every saved operand copy are defined when read.
8. A flag kept across a later compare is not left in the CPU flags.
9. The signed-mul division check never divides by zero or computes LLONG_MIN / -1.
10. The exact path's spill slots A and B are not reused while still to be read.
11. `_p` with a bit-field third argument checks against the field's width.
12. `_p` evaluates the third argument's side effects, volatile reads included.
13. The flag has type `_Bool`.

**Checked by.**
1. 384, 392-398 (third argument of `_p`: NOTHING)
2. 466, 472
3. 576-582 for fits32 and LP64, 910-917 for narrow_all; NOTHING for 64-bit operands that need no cast (565-568). FAILS.
4. 503, 555-556; the two disagree for `_Bool` (VT_BOOL > VT_INT, while 367-368 only excludes VT_LLONG). FAILS.
5. 503, 529-533, 1019
6. 887-903, by arithmetic on the operand ranges
7. NOTHING (585-587: open lexpand report; 205-209: new report)
8. 55, vcheck_cmp in vrott/vswap
9. 761-782
10. 137 covers only the allocation of A; after 141 NOTHING
11. NOTHING (997, 1047 use the declared type)
12. NOTHING (1001 pops the unloaded value)
13. NOTHING (flag is the int result of a compare)

**Tried.**
- 3: `out/alias64.c`, `__builtin_add_overflow(*p,*q,p)` on `long long`: flag 0, hosts 1; add, sub, signed mul broken. Wrong at -O0 too (judge "o0"): ovf-64bit-operand-reread-after-store-through-result.md. `out/loop.c` meets it with a local: `__builtin_mul_overflow(k,v,&k)`.
- 4: `out/boolmul.c`, `(int)-1 * (_Bool)1` and `(_Bool)1 * (signed char)-3` into `unsigned long long`: flag 0, hosts 1. Wrong at -O0 too (judge "o0"): ovf-bool-operand-unsigned-64bit-product-flag-lost.md.
- 7: `out/k1.c`, `out/k3.c`: hit; `out/narrow.c`, `out/narrow2.c`, `out/h1-4.c`, `out/n16.c`: o0, same bug (ovf-exact-narrow-signed-result-undefined.md).
- 5: `out/exact.c`, 8 mixed type combinations: o0; every difference is in the stored value of f4 (`short`) and f7 (`signed char`), flags all agree: condition 7.
- 11: `out/bfp.c`: rejected, clang has no `_overflow_p`. Not tested.
- 10, 12, 13: not run.

**Open.**
- 11 and 13 come from reading only.
- The typed builtins and the `_p` paths hardly ran.

## `ovf_exact`

- hash: 840be092e0
- status: draft
- report: ovf-bitint-result-checked-at-container-width.md, lexpand-coalesce-destroys-shared-vreg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Replaces `res a b` on the vstack by the overflow flag of `a op b` computed exactly, and stores the truncated
result through `res` when `store` is set.

**Needs.**
1. Each operand is extended to 64 bits by its own signedness, and `sa`/`sb` say that signedness.
2. Both operands are read once, before the store through `res` (aliasing, volatile).
3. Slots A and B are distinct and nothing overwrites them while they are still read.
4. add/sub: (H, L) is the exact result, and the flag is true iff it does not fit the result type.
5. mul: the flag is true iff |a|*|b| wraps 64 bits or the signed product is outside the result's range.
6. `w` is the precision of the result type.
7. A value duplicated on the vstack (`ovf_dup`) keeps its definition through casts of the copy.
8. Temporary slots are available (at most 8).

**Checked by.**
1. overflow.c:135, 139; callers 507 and the `_p` case.
2. overflow.c:136, 140 (`ovf_spill` copies, also when the cast is a no-op).
3. overflow.c:137 while A is allocated. After line 141 neither slot is on the vstack; this is safe only because no
   scalar integer op between there and the end calls `get_temp_local_var` (grep of its callers).
4. overflow.c:149-223.
5. overflow.c:262-318.
6. NOTHING (overflow.c: `unary_builtin_overflow` takes it from the basic type): see the `_BitInt` report.
7. NOTHING at lines 207-209: signed 8/16-bit results store an undefined vreg (lexpand report, "Second way").
8. overflow.c:104 (an error, not wrong code).

**Tried.**
- 3, 8: 7 struct-returning arguments around one builtin (`out/slots.c`): same.
- 1, 4, 5: sweeps over 20x20 edge values, 16 type triples (`out/m64.c`, `out/mn.c`). The differences traced were the
  lexpand report; `d7` (unsigned x long long, not this function) too.
- 1, 2: aliasing result, volatile operand, bit-field and `_Bool` operands, loop (`out/alias.c`): same.
- `_p` with hand-written expectations (`out/pred.c`): same.
- The `o0` programs: `bitint.c`, `bitint2.c`, `bitint3.c` flags: ovf-bitint-result-checked-at-container-width.md; their
  `_BitInt(12)` stored values, `e2.c` (`a1`, `a2`), `d2.c`, `d5.c` and the `mn.c` rows 2 and 5 (signed char / short
  results of 64-bit add/sub): lexpand-coalesce-destroys-shared-vreg.md "Second way"; `d7.c` mul, `e2.c` `m7`, `m64.c`
  row 7 (unsigned int x long long mul, `unary_builtin_overflow`'s 64-bit path): the same report's main case (the
  zero-extended copy `T1` read by the check is never defined, -O0 IR).

**Open.**
- `m64.c`/`mn.c` ended `o0`, so no line coverage for them, and -O1 and up were not compared on those sweeps. The rows
  with signed char/short results are masked by the known bug: their flags and stored values were not checked separately.
- `_p` with a bit-field dummy (gcc uses its precision) was not run: clang has no `_p`.
- Slot exhaustion (line 104) was not reached.

## `ovf_dup`

- hash: c9075f7da0
- status: draft
- report: lexpand-coalesce-destroys-shared-vreg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a copy of the stack entry d below the top (vpushv of vtop[-d]).

**Needs.**
1. The entry copied is already materialised (a register/vreg that has its defining instruction emitted); a lazily extended or narrowed temp copied here is defined for only one of the two copies.
2. d is within the stack.

**Checked by.**
1. NOTHING (callers: ovf_exact lines 204-209 dup the `gen_cast(res_type)` result; unary_builtin_overflow line 928 does the same with vpushv). The narrowing is emitted, but the widening of the copy emits an ASSIGN that coalesces into it and renames its dest (put.c can_coalesce), so the stored entry's vreg loses its definition.
2. callers (fixed offsets).

**Tried.**  `__builtin_sub_overflow(int,int,short*)` and `add(int,long long,signed char*)`: stored result is r4 garbage at -O0 (out/r2.c, r1.c, g2.c), wrong at every level. Judged "o0". Verification: second way of lexpand-coalesce-destroys-shared-vreg.md (same coalescing peephole, cast.c site).

**Open.**  Whether the exact path's mul branch dups of ovf_mag_neg results are all materialised (gv before dup); g1.c/g3.c showed no diff there.

## `ovf_cast`

- hash: 74dc852e70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Casts vtop to the plain type t (no ref).

**Needs.**  none beyond the types (t is a scalar integer type).

**Checked by.**  trivial.

**Tried.**  Ran in g1-g3 sweeps.

**Open.**  nothing

## `ovf_cmp`

- hash: 6c5f802842
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits compare `op` on the top two entries and forces the flag into an integer register.

**Needs.**  none beyond the types (two integer operands on top).

**Checked by.**  trivial; gv(RC_INT) removes VT_CMP.

**Tried.**  Ran in all sweeps, no diff attributable.

**Open.**  nothing

## `ovf_cmp_keep`

- hash: 9f91ecea45
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compare that is forced into a register only when PTR_SIZE == 8 (on ARM 64-bit compares are already values).

**Needs.**  none beyond the types (on ARM the compare yields a value at once; a compare of 32-bit operands might stay VT_CMP).

**Checked by.**  trivial on ARM; the 32-bit compare case (fits32 path) is followed by vrott/vswap in callers, which call vcheck_cmp.

**Tried.**  g2/g3 sweeps cover fits32 add/sub with int operands: flags right.

**Open.**  x86_64 not judged.

## `ovf_is_neg`

- hash: 6ed56dca1c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces a 64-bit pattern x by (x < 0) as signed.

**Needs.**  none beyond the types (vtop is a 64-bit value; the cast to signed LLONG reinterprets).

**Checked by.**  trivial.

**Tried.**  g1 sweep (add/sub of sl/ul into all result types): same.

**Open.**  nothing

## `ovf_ld`

- hash: 34cf96e3a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes an lvalue load of the 8-byte unsigned slot.

**Needs.**  none beyond the types (slot holds a stored 64-bit pattern).

**Checked by.**  trivial.

**Tried.**  g1 same.

**Open.**  nothing

## `ovf_spill`

- hash: d75b951ec0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Pops a 64-bit value from the stack into a fresh 8-byte temp slot (errors if no slot).

**Needs.**
1. The value on top is a 64-bit pattern (callers cast to ull first).
2. The slot is not reused while A/B are still read.

**Checked by.**
1. callers cast with ovf_cast(ull) at lines 135, 139.
2. ovf_exact line 137: reloads B before allocating A; get_temp_local_var frees on vpop of the load? (not proven).

**Tried.**  g1 (64-bit operands, all result types): no diff; the error line 104 is not reached.

**Open.**  Lifetime of the temp slots across the whole expression (an operand with a nested overflow builtin).

## `ovf_mag_neg`

- hash: 40abbd82b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes (x < 0) and |x| as unsigned 64-bit for the signed pattern in slot x.

**Needs.**
1. The arithmetic shift by 63 yields all ones or zero.
2. |x| = (x ^ s) - s is computed in unsigned arithmetic, so LLONG_MIN gives 2^63.
3. The two ovf_dup(1) copies of s are materialised.

**Checked by.**
1. line 117 SAR on a signed LLONG value (ovf_cast(VT_LLONG) at 115).
2. line 118 cast to ull before ^ and -.
3. NOTHING explicit; s comes from a shift whose result is in registers.

**Tried.**  g1 sweep: sl/ul x all combos mul with values incl. LLONG_MIN, -1, 0x8000..: all same as hosts.

**Open.**  Dup copies of s on a register-pressure path were not stressed.

## `ovf_needs_exact`

- hash: eaf4d08306
- status: draft
- report: lexpand-coalesce-destroys-shared-vreg.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the operands must take the exact (slot-based) path instead of the cheap result-typed path.

**Needs.**
1. any 64-bit operand into a <=32-bit result is exact.
2. A 64-bit result with an operand of another signedness is exact, except narrower unsigned operands into a signed result.
3. Signed <=32-bit operands into unsigned 64-bit mul use signed_to_unsigned_mul instead.
4. Every operand combination left for the cheap path really has defined copies in it (cheap path correct).

**Checked by.**
1. line 359-360.
2. line 356-357, 371.
3. line 361-369.
4. NOTHING: a mixed-signedness 8/16/32-bit mul into signed ll reaches the cheap path, whose generic 64-bit multiply goes through lexpand; lexpand's coalesced ASSIGN renames the widened first operand, so the copy a2 has no definition (open report lexpand-coalesce-destroys-shared-vreg.md; IR `CMP T5,#0` with T5 undefined).

**Tried.**  g1-g3 sweeps over all type triples: found `mul(int, unsigned, long long*)` wrong flag (out/r3.c, g3.c: o0, every level; 2466 lines, all mixed-signedness mul into long long). Verification: a duplicate of lexpand-coalesce-destroys-shared-vreg.md.

**Open.**  The typed s/u builtins set is_unsigned independently of the pointer type, not exercised.

## `ovf_is_integer`

- hash: dcd9d9f184
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for bool, char, short, int, long long base types (enums have VT_INT).

**Needs.**  none beyond the types.

**Checked by.**  trivial; "no" is the safe answer (an error).

**Tried.**  nothing.

**Open.**  nothing

## `ovf_check_operands`

- hash: a3db117b6a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors unless both operands (vtop[-1], vtop) are integers.

**Needs.**  none beyond the types.

**Checked by.**  trivial; only a diagnostic.

**Tried.**  g1-g3 reached it.

**Open.**  nothing

## `ovf_check_result_pointer`

- hash: f4563e1b1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors unless the third argument is a pointer to a non-const integer other than bool and enum.

**Needs.**
1. The pointer type is VT_PTR.
2. The pointee is integer and not bool/enum.
3. The pointee is not const.

**Checked by.**
1. line 392.
2. line 395.
3. line 397.

**Tried.**  nothing beyond the sweeps (valid programs only); _BitInt width is an open report.

**Open.**  Volatile pointee kept in res_type, passed to casts; not tried.

## `ovf_convert_operands`

- hash: 73df86d46a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Converts the typed builtins' two operands to the pointee type of the result, ignoring const/volatile.

**Needs.**
1. vrott sequence restores the order a b res_ptr.
2. The operands are assignable to the result type.

**Checked by.**
1. lines 407-413 (rott 3, swap, swap, rott 3 twice).
2. gen_assign_cast verifies the assignment.

**Tried.**  out/o1.c (verification): __builtin_sadd/umul/ssub/uadd_overflow at their limits: all 11 lines ran, `same`.

**Open.**  Typed builtins with a result type other than int/unsigned.
