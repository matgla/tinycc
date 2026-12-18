# source/frontend/gen/op/ubsan.c

## `ubsan_fix`

- hash: e3676aad03
- status: draft
- report: none
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: rewrites

**Says.**  Replaces vtop (of type t, after the caller's cast) by a value that can be copied on the value stack and read several times with the same result: a vreg for 32-bit, a read of an anonymous 64-bit local (assigned once from the value) for long long; constants stay as they are.

**Needs.**
1. vtop already has type t (a caller's ubsan_cast ran), so the ASSIGN and the re-pushed local have the right width and signedness.
2. A constant (no LVAL, no SYM) needs no fixing; every other vtop, including a CMP/JMP value, a volatile lvalue, a bitfield, a lazily extended pair, is materialised exactly once.
3. After gv(), vtop->vr names the vreg that holds the whole 64-bit value (both halves defined), so the ASSIGN reads a defined source.
4. The ASSIGN is not folded into or coalesced with the defining instruction, so other copies of the TEMP on the stack stay defined.
5. The anonymous local has its own frame slot and vreg, is not reused or freed before its last read (all reads are inside the one expression's generation), and no other code writes it.
6. The `vr < 0` fallback (plain gv, unsafe for a 64-bit pair) is not taken for a 64-bit operation that is checked.
7. Nothing is emitted when code is off (nocode_wanted).
8. For 32-bit values the vreg returned by gv is not a variable's own vreg that could change before the last copy is read.

**Checked by.**
1. ubsan.c: callers cast just before (ubsan_operands 398-402, 499-500, 558-559 result of a gen_op in the unsigned type, 646-650, 901-902); ubsan_promoted / ubsan_common give t. At 472 the operands were cast to VT_LLONG and `gen_op('*')` gives that type.
2. ubsan.c 355 (const early return); 359/373 gv. In load.c, gv: the first test excludes VT_CMP, VT_JMP, VT_JMPI, bit-fields and lvalues from "already a vreg", so each is materialised.
3. load.c, gv: either vtop already names a vreg (not an lvalue), or a new TEMP marked llong is defined by a LOAD, or tcc_ir_codegen_cmp_jmp_set makes one. Then ubsan.c 376. No line in ubsan_fix tests `vtop->vr >= 0`.
4. ubsan.c 372, 380-382 (prevent_coalescing set, then restored).
5. ubsan.c 362-365: tcc_ir_frame_alloc and a fresh vreg; re-read through 388-391; ubsan_result (406-413) turns an lvalue result into an rvalue.
6. vreg.c:136: tcc_ir_vreg_alloc_var gives -1 only when `ir` is NULL, and ubsan_on (ubsan.c 53-56) needs `tcc_state->ir`. (The first card had NOTHING here.) yc_check_range does not test ubsan_on, but gv itself stops with an error when `ir` is NULL.
7. ubsan_on at the entry of ubsan_gen_op (nocode_wanted). yc_check_range (yasc) has no such test in the code shown; it relies on tcc_ir_put.
8. load.c, gv: an lvalue is always read by a LOAD into a new TEMP; the IR of `a + b` with two int parameters is `T0 <-- P0 [LOAD]; T1 <-- P1 [LOAD]; T2 <-- T0 ADD T1`, so the copies name T0 and T1. (The first card had NOTHING here.) An rvalue that already names a VAR would keep it; no such value was seen, and no line excludes it.

**Tried.**
- First reading: out/a1.c, a2.c, a3.c, b1.c, b2.c, c1.c, c2.c, d1.c, d2.c: all "same".
- 1 to 5, 8 (random): out/s2_r1.c to s2_r12.c, 25 functions each (12 x 25): expression trees over int, short, signed char, long long, unsigned, unsigned long long, bit-fields of 5, 7 and 40 bits, volatile members, array elements; compound assignment, ++ and --, ternary, && and ||, calls, loops, if. 8 programs with -fsanitize=undefined, 4 with -ftrapv. Each function was kept only when gcc -O0 and clang -O1 with trapping UBSan ran it without a trap and agreed. 11 of 12 are "same".
  - out/s2_r6.c, function f9: "hit", and also without the `#pragma`: not this function. New: cmp-setif-fold-ignores-second-setif.md (`j && (a * 0)` with a 64-bit `a`; out/s2_mul0.c, out/s2_zshl.c).
  - s2_r2, s2_r7, s2_r10, s2_r11 and s2_r12 made the compiler hang at -O0, for s2_r2 and s2_r7 also shown without the `#pragma`: not this function. New: mul-const-int64-max-hangs-compiler.md (`x * INT64_MAX`; out/s2_mul_llmax.c). The five files now multiply by `LLONG_MAX - 1`, compile and are "same".
- 1, 3 to 5, 7, 8 (written by hand): out/s2_bound.c (-fsanitize=undefined) and out/s2_bound_trapv.c (-ftrapv): operands at the limits that must not trap (MAX - 1 + 1, MIN + MAX, MIN * 1, -1 * MAX, 0 * MIN, MIN / 2, the 32-bit product -2^31), x * x, post-increment values, variables changed after a sequence point, flags values as operands, `sizeof` and `if (0)` and skipped code, eight long long operands alive together, bit-fields and volatile in compound assignment, pointer walks, address-taken parameters written between two reads: both "same".
- No line coverage: the judge has no .gcno for this file. The IR of `a + (a < b) - b * c` shows the 64-bit branch (`V0 <-- T1 [ASSIGN]`), the IR of `a + b` the 32-bit one.

**Open.**
- Programs that must trap are outside the judge (undefined behaviour): that the checks fire is not shown here, only that they do not fire wrongly and that values are right.
- The yasc caller yc_check_range (item 7): the judge takes only C.
- Item 8 for an rvalue that names a VAR: by reading, no line.

## `yc_promoted`

- hash: a9bf4c8076
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the promoted integer type (VT_LLONG/VT_INT, keeping unsigned only for int and long long).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/v1.c (added in verification: yasc cast<int(...)> from int/long long/unsigned char/short/double/float and cast<align(4)>, all values in range): same.

**Open.**  nothing.

## `yc_check_range`

- hash: ef01543e9b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits a trap unless lo <= vtop <= hi, as one unsigned compare of (v-lo) > hi-lo.

**Needs.**
1. pt is the operand's promoted type, so the casts do not change the value.
2. lo and hi-lo fit pt (for 32-bit pt, truncation to int must give the intended unsigned bits).
3. v is read twice, so must be stable.

**Checked by.**
1. yasc_cast_check_int: pt from yc_promoted; ubsan_cast(pt) at 901.
2. yasc_cast_check_int clamps hi to umax / umax>>1; lo<0 branch: lo and hi-lo as 32-bit bits give the right window; when T is wider than a 32-bit source hi-lo truncates to 0xffffffff, so the test never fires (right).
3. ubsan_fix at 902.

**Tried.**  int32 source into int8/uint8/int16/uint64/int64 reasoned by hand; no program. out/v1.c (added in verification: yasc cast<int(...)> from int/long long/unsigned char/short/double/float and cast<align(4)>, all values in range): same.

**Open.**  Ranges narrower than a 64-bit T on a 32-bit source are by reasoning only.

## `yasc_cast_check_int`

- hash: 37c58dfd36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Traps unless the integer vtop lies in [lo,hi] of the target type T.

**Needs.**
1. pt equals the operand's value semantics (signedness of a char/short source is irrelevant since values are non-negative or sign-correct after promotion).
2. Unsigned source: only v<=hi needed (lo<=0 in T?) -- needs lo<=0 or caller says it fits.
3. Signed source, lo>=0: negative values are huge as unsigned.

**Checked by.**
1. yc_promoted (919).
2. 922-923: for unsigned source lo is ignored; the caller only calls when !yc_int_fits, and a T with lo>0 does not exist for integer types (ranges from yc_int_range).
3. 927 clamps hi to umax>>1.

**Tried.**  Hand-checked the 32/64 combinations; unsigned bitfield sources reach yc_promoted as VT_INT|u, harmless. out/v1.c (added in verification: yasc cast<int(...)> from int/long long/unsigned char/short/double/float and cast<align(4)>, all values in range): same.

**Open.**  Not run: no program reached these functions' lines.

## `yc_push_float`

- hash: f8b1c08f97
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a constant of float/double/long double type T with value V.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/v1.c (added in verification: yasc cast<int(...)> from int/long long/unsigned char/short/double/float and cast<align(4)>, all values in range): same.

**Open.**  nothing.

## `yasc_cast_check_float`

- hash: 35221b38e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Traps unless LO < v (or <=) and v < HI, NaN fails.

**Needs.**
1. The bounds are exactly representable in the source float type, else a valid edge value traps or an invalid passes.
2. v is read twice.
3. NaN traps.

**Checked by.**
1. Caller yasc_cast.c: yc_value_checks rounds-tests lo-1 and falls back to lo, non-strict; hi+1 is a power of two so exact.
2. ubsan_fix(ft.t) at 952.
3. 'not (a&b)': comparisons are false for NaN.

**Tried.**  Reasoned for float/double sources into int32/int64/uint32. out/v1.c (added in verification: yasc cast<int(...)> from int/long long/unsigned char/short/double/float and cast<align(4)>, all values in range): same.

**Open.**  long double is double on ARM; no program run.

## `yasc_cast_check_align`

- hash: a2fbda8223
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Traps unless the pointer vtop is a multiple of N; the value stays on the stack with its pointer type.

**Needs.**
1. N is a power of two.
2. vtop is read twice (fixed).
3. The trap pops only the condition, vtop keeps the pointer.

**Checked by.**
1. Caller yasc_cast.c:779 (align_n from the cast syntax; not re-checked here).
2. ubsan_fix(VT_PTR) at 1039.
3. fe_trap_if pops the condition; 1046 restores the type.

**Tried.**  out/v1.c (added in verification: yasc cast<int(...)> from int/long long/unsigned char/short/double/float and cast<align(4)>, all values in range): same.

**Open.**  Whether align_n is validated as a power of two in the parser.

## `ubsan_param_bounds_mark`

- hash: 9d305d4a62
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the current count of recorded array-parameter bounds.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/v2.c (added in verification: an inlined function with an `int a[4]` parameter under -fsanitize=bounds): same.

**Open.**  nothing.

## `ubsan_param_bounds_release`

- hash: f57d3fe09c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops bounds recorded after MARK (never raises the count).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/v2.c (added in verification: an inlined function with an `int a[4]` parameter under -fsanitize=bounds): same.

**Open.**  nothing.

## `ubsan_local`

- hash: 385c0ad8ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a 4-byte anonymous local vreg and fills *SV as its lvalue; 0 when no vreg.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  nothing.

**Open.**  nothing.

## `ubsan_keep`

- hash: d21b829e10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores vtop into a new local *SV and pops it; 0 (value popped) when no local.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  nothing.

**Open.**  nothing.

## `ubsan_param_bound_wanted`

- hash: 3ae6b9d013
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: does array parameter ARG get a recorded bound (answer 0 only skips a check).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  nothing.

**Open.**  nothing.

## `ubsan_param_bound`

- hash: a5099104ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Keeps the parameter value (and size, if dynamic) in locals and records them as the next bound.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  nothing.

**Open.**  nothing.

## `ubsan_ir_defines`

- hash: df921ad004
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when some instruction (other than a store through it) defines vreg VR.

**Needs.**
1. Every defining op is looked at: each op with has_dest except stores through a pointer and param-passing ops.
2. An instruction defining VR in a way the loop skips would hide a write.

**Checked by.**
1. loop 1168-1179 over all instructions.
2. NOTHING for a STORE_POSTINC/STORE_INDEXED whose dest is VR itself (assumed to write memory only); asm outputs not examined.

**Tried.**  Typical `p = x`, `p++`, `p += n`, and address-taken cases reasoned; not run.

**Open.**  Inline asm / setjmp-style writes to the parameter.

## `ubsan_param_bounds_finish`

- hash: b0ea108041
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites `param - start` to 0 where the parameter is never defined or address-taken.

**Needs.**
1. pvr is a PARAM vreg never defined or address-taken during the body.
2. The SUB's src1 is that vreg and src2 the start copy.
3. start is never modified (it is anonymous).

**Checked by.**
1. 1194, 1197 (addrtaken, ubsan_ir_defines).
2. 1205-1207.
3. start is created only by ubsan_keep.

**Tried.**  Not attacked with a program (the wrong bound recorded by ubsan_param_subscript was found first).

**Open.**  A write to the parameter via a nested function or asm.

## `ubsan_param_subscript`

- hash: 778f31fcf0
- status: draft
- report: ubsan-param-bound-shared-typedef-ref.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits an out-of-bounds trap for base[ix] when base has a recorded array parameter's type, comparing (base-start)+ix against n.

**Needs.**
1. The bound found for base is the one of the parameter base was derived from.
2. ix and base-start are cast to the same unsigned width without a wrap that hides an overflow.
3. vtop/vtop-1 order handled for ix==vtop or not.

**Checked by.**
1. NOTHING: pb is chosen only by `ubsan_param_bounds[i].ref == base->type.ref` (1226-1228), the Sym of the pointee array type. Parameters of one typedef share that Sym, so a[i] uses b's bound (the innermost match).
2. 1231, 1241-1248, 1258-1260 casts.
3. 1239-1252.

**Tried.**  p1.c (o0: tcc traps, hosts print 26 and 84), p2.c (the same with plain `int a[4], int b[4]`: judge "same", correct). Bug: ubsan-param-bound-shared-typedef-ref.md.

**Open.**  The same with typeof(a) locals (also shares ref); not run.

## `ubsan_common`

- hash: b6bd7d5d74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the usual-arithmetic-conversion type of two promoted types (llong wins, unsigned if the llong side or, for int, either side is unsigned).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ubsan_operands`

- hash: 34fb2e08f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Casts both stack operands to t and makes each safe to read twice.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ubsan_result`

- hash: 04ff4971ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns stack `a b r` into `r` cast to t, a register rvalue.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ubsan_cmp`

- hash: 7bbbe6ffcc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  gen_op of a comparison, forced into a register.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ubsan_is_const`

- hash: 96a1772cea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a plain integer constant (no lvalue, no symbol).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ubsan_push_min`

- hash: bb9749c96a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes INT_MIN or LLONG_MIN according to t.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ubsan_division`

- hash: 632c2d8b24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits the zero-divisor test and the MIN / -1 test (signed), then the division or remainder of the operands cast to t.

**Needs.**  1. both operands converted to t and stable (ubsan_operands)
2. the divisor is tested against 0 before the division when SAN_DIV_ZERO is on
3. signed: a == MIN && b == -1 is tested when SAN_SIGNED_OVERFLOW is on
4. the site records the operands before they are consumed

**Checked by.**  1. line 609
2. lines 615-622
3. lines 623-636
4. lines 613-614 (copies taken before the tests)

**Tried.**  a2.c: signed/unsigned/llong mixes, `%`, a bitfield and char operands: same at every level (25 of 25 lines ran). Handler-mode records not judged.

**Open.**  The report of a handler-visible wrong operand was not looked at.

## `ubsan_shift`

- hash: 9a72c5357a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Tests the shift count against the width and, for signed <<, the base against the sign bit, then emits the shift.

**Needs.**  1. left operand cast to the promoted left type t, count kept in its own promoted type bt
2. count < width tested as one unsigned compare
3. shift-base: (unsigned)a >> ((w-1-b)&(w-1)) != 0 only for signed <<
4. w matches the width of t

**Checked by.**  1. lines 645-650
2. lines 658-667
3. lines 668-687 (relies on 2 when SHIFT_EXP is on; with only shift-base the count is out of range, which is UB anyway)
4. line 643

**Tried.**  a2.c: int and llong bases, llong count, count 0, 30 and 20, char/short bases: same at every level.

**Open.**  Left operand a bitfield of llong type <= 32 bits (promoted to int by ubsan_promoted) not run.

## `ubsan_gen_op`

- hash: 14452fa13d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Decides whether a binary op is sanitized and, if so, emits it with its tests (returns 1), otherwise leaves it to the caller (returns 0).

**Needs.**  1. both operands are integer, not pointer/float/complex/vector
2. both-constant operands are left to constant folding
3. +,-,* only when signed result type and signed-overflow (or -ftrapv) is on
4. shifts only when a shift check is on
5. / and % only when zero or signed-overflow check applies

**Checked by.**  1. lines 698-701 (ubsan_promoted)
2. line 696
3. lines 712-713
4. lines 704-705
5. lines 719-720

**Tried.**  a2.c: comparisons as operands (`(a<b)+(c<d)`, `<<`, `*`), bitfields, narrow types, unsigned mixes: same at every level. Pointers returned 0 via a1.c: -.

**Open.**  Result type of tcc's own gen_op for exotic bitfield widths (unsigned long long:32) not compared.

## `ubsan_gen_neg`

- hash: 187d820936
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Generates `0 - x` through ubsan_gen_op('-') with the overflow reported as a negation.

**Needs.**  1. ubsan_negating is reset on every path (it is, after the call returns)
2. the 0 pushed has the operand's type

**Checked by.**  1. lines 732-734
2. caller unary.c:1398

**Tried.**  a2.c: -a for char/int/bitfield/unsigned: same.

**Open.**  Nothing.

## `ubsan_access_kind`

- hash: a3ef077b16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks the pending type_mismatch records of lv's pointer vreg as a store or member access and drops the entry.

**Needs.**  1. lv's vreg is the one ubsan_deref noted
2. the byte patched lies inside .data
3. the pending table is compacted correctly

**Checked by.**  1. lines 758-762
2. line 769
3. line 772-773

**Tried.**  Handler-mode only (records are written only for handlers); not judged: the host has its own handler.

**Open.**  Behaviour when two derefs share a vreg after copying is not looked at.

## `ubsan_note_pending`

- hash: 9ae4cd0784
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Remembers the records of the latest deref keyed by pointer vreg, dropping the oldest when full.

**Needs.**  1. nrec of the site fits recs
2. a full table drops exactly one entry

**Checked by.**  1. ubsan_record caps nrec at 2
2. lines 780-784

**Tried.**  Not judged (handler mode only).

**Open.**  Nothing.

## `ubsan_deref`

- hash: 03ccab4255
- status: draft
- report: ubsan-null-check-on-address-of-deref.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits the null and alignment tests of a computed pointer about to be dereferenced.

**Needs.**  1. the pointer is really accessed (an `&*p`, `&p[i]` with i==0 only forms the address)
2. only computed pointers are tested
3. alignment is never over-claimed (capped at 4, skipped when underaligned/packed)
4. the tested pointer is read straight from its vreg

**Checked by.**  1. NOTHING: the test is emitted when indir() builds the lvalue, before an `&` is seen
2. lines 802-804
3. lines 821-822, 841
4. line 816

**Tried.**  a1.c, b1.c-b4.c: `&*p`, `&p[0]`, `&*sp`, `&p[i]` with null p: tcc traps at -O0 (o0), hosts print 1 -> new bug.

**Open.**  Alignment test on `&((T*)q)->m` forms of a misaligned q not looked at.

## `fe_trap_if`

- hash: 1c03d7fc50
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops a condition and traps on true; pops only when no code is wanted.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  c1.c (claude-opus-5-5): yasc cast<int(T)> runtime checks that pass: same (3 of 5 lines; the nocode path 861-862 not run).

**Open.**  nothing

## `yc_push_int`

- hash: ca2c7cec37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes the constant v as type t (64-bit direct, else int then cast).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  c1.c (claude-opus-5-5): cast<int(uint8_t)>, cast<int(int8_t)> of a long long, cast<int(uint16_t)> of a uint64_t, values in range: same (6 of 6 lines).

**Open.**  nothing

## `ubsan_is_const_sv`

- hash: 8b4eef71a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the SValue is a plain constant (no lvalue, no symbol, value register VT_CONST).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_on`

- hash: b0d8c1f734
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when a sanitizer bit is enabled, code is being emitted, and the IR exists.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_site`

- hash: b116c171c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes a UbsanSite and sets handler, bit and optionally the first type.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_site_type`

- hash: 2834e68007
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a type to the site (max 2).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_site_arg`

- hash: 77f6d6fcb2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends an operand to the site (max 2).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_handler_on`

- hash: bb907819b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the bit is in handler mode (not trap mode) and not check_only.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_rodata`

- hash: 923f61bfaf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends LEN bytes to .rodata (4-aligned), merges with an identical literal and returns the symbol.

**Needs.**
1. strlit pool merge repoints vtop and rolls back the tail; the symbol read from vtop after merge is the surviving one.
2. vstack depth for one push/pop.

**Checked by.**
1. ubsan.c:109-111: sym taken from vtop after str_lit_pool_merge.
2. vpushsym/vpop pair, balanced.

**Tried.**  Runs in a1, a2 (merged descriptors/filenames) and output matched.

**Open.**  nothing found.

## `ubsan_type_desc`

- hash: 14c3fee5e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds a clang TypeDescriptor {kind,info,name} in .rodata.

**Needs.**
1. name fits d[] (name[128], d[132]).
2. integer kind/info = log2(bits)<<1|signed; float info=bits.
3. Storage class stripped from the name.

**Checked by.**
1. type_to_str(buf_size=sizeof name) bounds the name; d has 4+sizeof name.
2. lines 124-131; bit counts from type_size.
3. line 139.

**Tried.**  Handler mode never calls the descriptor consumer in valid programs, so a wrong descriptor is invisible to the judge (only a wrong output of a valid program counts).

**Open.**  nothing found.

## `ubsan_record`

- hash: bede278374
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the check's record in .data ({file,line,col 0}, type descriptor pointers, alignment/kind byte) and returns its symbol.

**Needs.**
1. size matches 12+4*nt (+4 when mismatch).
2. nt<=2 (ts[2], types[2]).
3. nrec<2 when remembering offsets.
4. Relocations at the right offsets.

**Checked by.**
1. line 159, memset 166.
2. callers: shift adds at most 2 types (ubsan.c:654-655).
3. line 173 explicit.
4. lines 170-172.

**Tried.**  a1/a2 ran it with 1 and 2 types; a1 also ran the mismatch lines 169 and 174 (judge: 18 of 18 lines), a2 did not; both same at every level (a wrong record has no valid-program effect in handler mode).

**Open.**  nothing found.

## `ubsan_push_handle`

- hash: 9f094a2681
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes an operand as a ValueHandle: 32-bit value into a register/constant, a long long copied to a fresh frame slot and pushed as its address.

**Needs.**
1. A fresh 8-byte slot per call, marked addr-taken so the register allocator keeps it in memory.
2. vstore stores the whole 64-bit value before the address is pushed.
3. Constants stay constants; everything else is in a register.

**Checked by.**
1. lines 188-195.
2. lines 197-204.
3. line 209.

**Tried.**  a1 ran the long long path (+,-,*,neg,shift,div at -O0..-O2 matched hosts). Frame slot lifetime across loops / many sites not stress-tested.

**Open.**  nothing found.

## `ubsan_call`

- hash: 35381bf894
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Emits __ubsan_handle_<check>[_abort](&record, operands...) and a TRAP after an abort variant.

**Needs.**
1. nargs<=2 so args[3] suffices.
2. Operands pushed on vstack are popped exactly.
3. vtop[i+1-nargs] addresses the pushed handles in order.
4. name fits 64.

**Checked by.**
1. ubsan_site_arg callers add at most 2.
2. lines 232-233.
3. line 230.
4. snprintf bounded.

**Tried.**  a1/a2 matched at all levels.

**Open.**  nothing found.

## `ubsan_trap_if`

- hash: 25f9f198b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Pops the condition and emits, on its true side, a handler call or a TRAP (const conditions: unconditional or nothing).

**Needs.**
1. vtop is a condition value; consumed exactly once.
2. A constant-true condition still emits the call even when the surrounding code is not executed on this path only because ubsan_on checked nocode_wanted at the caller.
3. nocode_wanted restored after test_gen.
4. Branch is backpatched to just after the call.

**Checked by.**
1. callers push the comparison.
2. callers guard with ubsan_on (NOTHING in this function itself: line 245 does not test nocode_wanted).
3. line 257/264.
4. line 263.

**Tried.**  a2: constant-trap conditions in untaken ternary arms and sizeof operands at -O0..-O2, no false trap.

**Open.**  nothing found.

## `gen_unreachable`

- hash: 7b43685160
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Emits a TRAP (preceded by the builtin_unreachable handler call when checked and in handler mode) and turns code off.

**Needs.**
1. ir exists and code is wanted.
2. The unchecked TRAP is marked unreachable so the optimizer may drop paths into it.
3. The mark lands on the TRAP just emitted.

**Checked by.**
1. line 281.
2. line 300.
3. line 299.

**Tried.**  a2 ran `if (x>1000) __builtin_unreachable();` with -fsanitize=undefined (checked path) matched. The unchecked path (line 300) not run: its marker is only a hint on already-correct IR.

**Open.**  nothing found.

## `ubsan_cast`

- hash: 4c335b87ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Casts vtop to the bare type t.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ubsan_promoted`

- hash: 7d58fd693a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the integer-promoted type (VT_INT/VT_LLONG with unsigned flag) of an integer operand, or 0.

**Needs.**
1. Result agrees with the type the actual operator uses (so the check's width equals the op's).
2. Bitfields: width<32 or signed -> int; 32 unsigned -> unsigned int; long long bitfields wider than 32 stay long long.

**Checked by.**
1. lines 320-326; the operator itself uses the gen_op promotion, not checked by this function.
2. lines 320-323.

**Tried.**  a1 used long long :32 / :40 / :20 bitfield shifts and arithmetic: hosts and tcc agreed at all levels.

**Open.**  nothing found.

## `ubsan_subscript`

- hash: b6d8482752
- status: draft
- report: ubsan-param-bound-shared-typedef-ref.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Before base[ix] is added, emits a trap/handler call when ix is out of range of a known-size array (or an array parameter via ubsan_param_subscript); one past the end allowed when addr_ok.

**Needs.**
1. the base/ix roles are identified right (array or pointer on either side)
2. only arrays of known, non-flexible size (n>1, not VLA, not union member) are checked
3. ix is promoted and made safe to read twice, vtop order restored
4. the compare is unsigned so a negative index fails
5. addr_ok is set only for a real `&base[ix]` final element

**Checked by.**  1. lines 1284-1293. 2. 1294-1300. 3. 1301-1322 (ubsan_fix, vswap pairs). 4. 1324-1327. 5. unary.c: unary_subscript_end passes addr_operand (also to an inner subscript of `&a[i][j]`; that only misses a trap, never a false one: NOTHING tested, not a miscompile).

**Tried.**  a1.c (-fsanitize=bounds,vla-bound: uchar/short/llong/bitfield indices, i[a], 2D, union, struct member arrays, &a[N]) same at all levels, 35 of 39 lines. b1.c same. b2.c, b3.c (identical), b4.c: judge `hit` (-O1/-O2/-Os print garbage) caused by the programs themselves: `union U u; u.a[0] = 7; r += u.a[uc];` with uc = 2 reads an uninitialized element (the hosts happen to see 0); with `union U u = {{7,0,0,0}}` every level prints the host output (claude-opus-5-5, tcc_run -O0/-O1/-O2). Not a bug.

**Open.**  Param-bound path is open report ubsan-param-bound-shared-typedef-ref.md. 1289, 1296, 1300, 1303 not run.

## `ssp_char_buffer`

- hash: 6155c93af7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the type is a char/bool array of >= 8 bytes, or a struct holding one (recursing through arrays of arrays).

**Needs.**
1. only char-sized elements count
2. size is the whole array's
3. struct members searched

**Checked by.**  1. line 1347. 2. 1348. 3. 1351-1354.

**Tried.**  c2.c (-fstack-protector, a char[9] in a block, struct with char[12] member) same.

**Open.**  Divergence from gcc, not a miscompile: char a[2][16] is flagged (inner char[16]), gcc treats an array of arrays as a plain array; _Bool arrays count, gcc counts only char types. Canary choice is invisible to output.

## `ssp_has_array`

- hash: 6afac1f59b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the type is an array/VLA or a struct/union holding one.

**Needs.**
1. recursion into struct members
2. arrays of any element type

**Checked by.**  1. 1362-1365. 2. 1360.

**Tried.**  c1.c -strong: struct C with array of struct; same.

**Open.**  nothing

## `ssp_begin_function`

- hash: 83d931f9c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets per-function ubsan/yasc state and sets ir->ssp (all, stack_protect) or ir->ssp_off (no_stack_protector, explicit without attribute).

**Needs.**
1. per-function state reset
2. no_stack_protector wins even under -all
3. explicit mode only protects attributed functions

**Checked by.**  1. 1376-1379 (reset runs before the mode test). 2. 1383 before 1385. 3. 1387-1388.

**Tried.**  c1.c/c2.c at -strong and plain mode: same; modes all/explicit and attributes (1382-1388 partly) not run.

**Open.**  attributes and -all/-explicit not exercised

## `ssp_note_local`

- hash: 299ce22dd4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks the function as protected when a frame-slot local qualifies (VLA; any array under -strong; char buffer otherwise).

**Needs.**
1. not applied once ssp/ssp_off set
2. VLA always
3. level-specific predicate

**Checked by.**  1. 1395. 2. 1397. 3. 1399-1402.

**Tried.**  c1.c, c2.c same.

**Open.**  line 1396 ssp_off case not run

## `ssp_note_frame_use`

- hash: 7a369fd171
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets ir->ssp for alloca (any level) or address-taken local (-strong only), unless ssp_off.

**Needs.**
1. ssp_off respected
2. only -strong counts address-taken

**Checked by.**  1. 1408 !ssp_off. 2. 1408 (alloca_ || SSP_STRONG).

**Tried.**  c1.c g2/g3 same.

**Open.**  nothing

## `ubsan_vla_bound`

- hash: 0202c8d945
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits a check that a VLA bound just evaluated is > 0 (== 0 when unsigned).

**Needs.**
1. constant bounds skipped
2. bound promoted and made stable before duplicating
3. signed: LE 0, unsigned: EQ 0
4. type is integer

**Checked by.**  1. 1417. 2. 1419-1423. 3. 1430. 4. 1420.

**Tried.**  a1.c f2, c1.c g4 (int and unsigned long long bounds) same.

**Open.**  1418/1421 not run

## `ubsan_signed_arith`

- hash: 86068fa3f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replaces the signed `a op b` (op + - *, also negation as 0 - x) on the value stack by its result, with a test that traps (or calls the ubsan handler) before the result is used when the operation overflows.

**Needs.**
1. Both operands are converted to type t and copied safely, so reading them again gives the same value (no re-evaluation, no clobbered slot or register).
2. 32-bit `*`: the exact 64-bit product is compared with the sign extension of its low word; overflow iff they differ.
3. 64-bit `*`: the divisor d is never 0 or -1, so r / d cannot itself trap; the MIN * -1 cases are caught separately; no false positive at the boundaries (LLONG_MIN*1, 2*(MIN/2), -1*MAX).
4. `+`/`-` with a constant operand (x+c, c+x, x-c): c has the right sign extension for its width and the direction (result below / above x) is right for every sign of c, including INT_MIN / LLONG_MIN. c == 0 returns the result without a test.
5. `+`/`-` without a constant: the sign-bit formulas ((a^r)&(b^r) for +, (a^b)&(a^r) for -) are right.
6. `c - x` (constant on the left of -) and 0 - x for negation go to the general path, not the one-comparison path.
7. The condition result survives (is in a register) until the trap test; the flags are not clobbered between the sub-comparisons.
8. The test is generated only when code is wanted (nocode_wanted: sizeof, dead `&&` branch), and the code after the test continues in the right basic block.
9. -ftrapv (no -fsanitize) always traps; with the handler on, the handler is called with the operands; valid programs never reach either.
10. The result is an rvalue in a register of type t, at -O0 through -O2/-Os.

**Checked by.**
1. 446 ubsan_operands, 395-403 / ubsan_fix 351-392 (gv for 32-bit, own frame slot for 64-bit)
2. 467-478 (cast to LLONG, mul, truncate and compare)
3. 490-546 (d = a + (a==0) + 2*(a==-1) at 505-515; MIN cases 530-546)
4. 562-582 (c from b/a, `(int32_t)c` at 569, `up` at 576); c == 0 at 570 (ran in b1.c via z1..z5)
5. 585-599
6. 562: the const test applies to a only for '+'; the negating case 0 - x takes the general path
7. ubsan_cmp 418-422 (gv(RC_INT)) for the 64-bit mul; 599 / 581 are the last comparison before trap_if
8. ubsan_trap_if 257-264 saves/restores nocode_wanted; ubsan_on 55 includes !nocode_wanted (for the SAN_ test; the -ftrapv path at 460 sets bit = 0)
9. 460-461
10. 480-481, ubsan_result 412-413

**Tried.**
- out/a1.c 32-bit add/sub/mul/neg/inc/dec/compound-assign at INT_MIN/INT_MAX boundaries, constant on either side, short/char operands, -fsanitize=undefined: same (65 of 123 lines ran; the 64-bit paths are a2.c).
- out/a2.c the same for long long incl. 64-bit mul boundaries (MIN*1, 2*(MIN/2), -1*MAX, 3037000499^2, 2^32 * -2^31), const forms: same.
- out/a3.c struct members, arrays in loops, volatile loads, mixed int*ll, -fsanitize=signed-integer-overflow: same.
- out/a4.c -ftrapv at the boundaries: same (120 of 123).
- out/b1.c zero constant, `?:`, sizeof and `0 &&` (nocode_wanted), bitfields, VLA, switch on result, mixed unsigned, chains: same (119 of 123).
- out/b2.c globals, compound assignments, double negation, absolute difference, loops, -fsanitize=bounds together: same (121 of 123).
  Only valid programs can be judged, so a false negative (an overflow that is missed) was not tried; only false positives and wrong values.

**Open.**
- Lines 449-450 (negate site) ran only in some programs; 481 (result still an lvalue after the 32-bit mul) never ran.
- Missed overflows cannot be shown by the judge (the hosts trap on them); detection of a real overflow was not tried, nor the handler call path (-fsanitize-recover / a custom handler) or -fsanitize-trap interplay.
- Not tried: float-abi hard, -Os specifically beyond what the judge's levels did.

## `yasc_cast_check_enum`

- hash: 27d7fa24f2
- status: draft
- report: yasc-enum-cast-check-llong-truncates-diff.md, yasc-enum-cast-check-span-signed-overflow.md, yasc-enum-cast-check-unsigned-matches-negative-enumerator.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits the runtime check for `cast<enum(E)>` using a contiguous range test, a 32-bit bitmask test when `hi - lo < 32`, or a conjunction of `!=` tests.

**Needs.**
1. `n >= 1` (`vals` non-empty).
2. Span `hi - lo` is computed without signed `long long` overflow before `< 32` and `+ 1` checks.
3. Only enumerators representable in the source type may match (no wraparound modulo source width).
4. In the bitmask path (`hi - lo < 32`), `(v - lo) > (hi - lo)` is checked in the full promoted width `ut` before truncating to 32-bit `unsigned int` for the mask shift.

**Checked by.**
1. `yasc_cast.c`:528 returns early if `!n`.
2. NOTHING (`ubsan.c`:986, 994 compute signed `hi - lo`).
3. NOTHING (`ubsan.c`:988, 1002, 1027 pass `lo`/`vals[i]` modulo `pt`/`ut`).
4. NOTHING (`ubsan.c`:1004 casts `v - lo` to `VT_INT | VT_UNSIGNED` before `TOK_UGT` at 1008).

**Tried.**  `out/yasc_enum_cov.c` (`same`, 51 of 52 lines ran) and `out/yasc_enum_overflow.c` (`same`, hits line 975; 52 of 52 lines covered across both). `out/yasc_enum_llong.c` (`o0`, new bug `yasc-enum-cast-check-llong-truncates-diff.md`: `0x100000000LL` silently passes `enum E { A = 0, B = 2 }`). `out/yasc_enum_overflow2.c` (`o0`, new bug `yasc-enum-cast-check-span-signed-overflow.md`: valid enumerators `10` and `LLONG_MAX` trap when `lo = -1`). `out/yasc_enum_64bit_val.c` (`o0`, `yasc-enum-cast-check-unsigned-matches-negative-enumerator.md`).

**Open.**  Nothing.
