# source/frontend/gen/builtin/overflow.c

## `unary_builtin_overflow`

- hash: 51eae68d3b
- status: draft
- report: ovf-result-type-int-not-bool.md, ovf-p-bitfield-third-argument-wrong-bits.md, ovf-p-64bit-not-a-constant-expression.md, ovf-p-volatile-third-argument-not-read.md, lexpand-coalesce-destroys-shared-vreg.md, ovf-64bit-operand-reread-after-store-through-result.md, ovf-bitint-result-checked-at-container-width.md, ovf-bool-operand-unsigned-64bit-product-flag-lost.md, mul-const-int64-max-hangs-compiler.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: fact

**Says.**  Parses `__builtin_*_overflow[_p]`, emits the arithmetic, stores the truncated result (non-`_p`) and leaves the overflow flag on the value stack.

**Needs.**

1. The third argument is a pointer to a non-const integer type other than `_Bool` and enum (non-`_p`).
2. Operands are integers (generic and `_p` forms).
3. Typed forms convert their operands to the result type before the operation.
4. The flag has type `_Bool`.
5. Signed or unsigned reading of the result follows the result type (generic) or the builtin's name (typed).
6. A 64-bit operand, or a signedness mix in a 64-bit result, is checked on the exact value.
7. The 32-bit add/sub shortcut is taken only when both operands convert to the result type unchanged.
8. In the narrow path the wide type holds the exact result, or a wrapped one that cannot look in range.
9. The signed-into-unsigned 64-bit multiply shortcut accepts exactly the operands `ovf_needs_exact` passed to it.
10. Operands are values, not lvalues, before the store through the result pointer.
11. A duplicated or saved value keeps a definition while another stack entry names it.
12. The result is checked at the precision of the result type (`_BitInt`, bit-field).
13. `_p`: the third argument is evaluated for side effects only, volatile reads included; its value is not used.
14. `_p` on constants is a constant expression.
15. The internal signed arithmetic is not trapped by `-fsanitize=undefined`.
16. The exact path's sum, difference and magnitude-product tests are correct for every signedness mix and width.

**Checked by.**

1. overflow.c:392-398
2. overflow.c:384-385 (lines 476, 1033)
3. overflow.c:466, 472 (`ovf_convert_operands`)
4. NOTHING (ovf-result-type-int-not-bool.md)
5. overflow.c:465, 471, 478, 1028
6. overflow.c:354-371, 503-512, 1049
7. overflow.c:521-534
8. overflow.c:504-520 sends 64-bit operands away; 930-933, 1063 widen by the result's signedness (argued by hand, no line states it)
9. NOTHING for `_Bool` (ovf-bool-operand-unsigned-64bit-product-flag-lost.md)
10. overflow.c:583-589, 940-947 for 32 bits and narrower; NOTHING for 64-bit (ovf-64bit-operand-reread-after-store-through-result.md)
11. overflow.c:137 in `ovf_exact` for slot B only; NOTHING for the copies at 592-594, 952-961 (lexpand-coalesce-destroys-shared-vreg.md)
12. NOTHING (ovf-bitint-result-checked-at-container-width.md, ovf-p-bitfield-third-argument-wrong-bits.md)
13. NOTHING for a volatile operand: overflow.c:1031 pops the unloaded lvalue (ovf-p-volatile-third-argument-not-read.md); other side effects are emitted by the parse
14. NOTHING for the exact path (ovf-p-64bit-not-a-constant-expression.md)
15. NOTHING
16. overflow.c:164-216, 233-318 (traced by hand, stack indices included; run only in part, see Open)

**Tried.**

- 15: `out/t_san.c`, u32*u32 into int and LLONG_MAX*3 into long long under `-fsanitize=undefined`: same.
- 8, 16: random mixes of 8 operand types and `long`, three ops (`out/mix1b.c`, `out/mix2b.c`, `out/mix0_1b.c`): same.
- 3, 7, 10: `out/alias2.c`, result aliasing an operand (32-bit and narrower), packed-member results, compare and `&&` operands: same.
- 13: `out/p2.c`, `_p` over random types, `n++` / volatile / `&&` third arguments: no difference (verdict `missed`, low line coverage, so it proves little).
- 13: `out/vp.c`, disassembly: the volatile third argument is not read (gcc reads it).
- 8, 10, 16, the sweeps that ended `o0` (`out/mix0_0.c`, `mix1.c`, `mix2.c`, `alias.c`, `k.c`, `f7.c`), compared line by line with gcc at -O0, -O1, -O2 and -Os (verification): every differing row is lexpand-coalesce-destroys-shared-vreg.md: the flag of a 64-bit-result multiply with a narrow or constant operand (f4 and f6 of mix0_0, f6 of mix1, f3 of mix2, k; the copy read by the check has no definition in the IR of the mix1, mix2 and k shapes), or a stored `short`/`signed char` result (alias row 10, f7). All other rows agree at every level.
- 8, 16 with `signed char` and `short` results: `out/flag0.c`, 40 random type triples, flags only: same at every level.
- `out/mix0.c`, `mix0_1.c`, `hang2.c`: the compiler hangs on a multiply by INT64_MAX (mul-const-int64-max-hangs-compiler.md).

**Open.**

- The known lexpand/coalescing bug masks the flag of 64-bit multiplies with a narrow operand and the stored value of `signed char`/`short` results; redo those rows after it is fixed.
- No line coverage for the programs judged `o0`. The typed builtins ran only as umul (`alias.c`, `alias2.c`) and one unevaluated sadd, and `_p` only in `p2.c`, `t_bf*.c`, `bf.c`.
- yasc mode, hard-float, x86_64 (`PTR_SIZE == 8` branches) and `-g` not tried.
- Volatile 64-bit operands: read more than once by construction (same condition as 10); not run.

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
