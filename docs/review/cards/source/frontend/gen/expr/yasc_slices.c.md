# source/frontend/gen/expr/yasc_slices.c

## `yasc_sentinel_store`

- hash: bac2eb390b
- status: draft
- report: sentinel-note-clobbered.md, yasc-sentinel-store-check-lost-after-rhs-index.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites+reports

**Says.**  For a store into the noted `[:0]` element it emits a trap (or a compile error) when the index equals len and the converted value is non-zero.

**Needs.**
1. Every store into a `[:0]` element finds that element's note.
2. A lvalue that is not that element never matches the note.
3. The index tested is the one the element address was computed from.
4. The slice len tested is the one the element was indexed with.
5. The value is evaluated once, and the same value is stored and tested.
6. The test converts the value as the store does (to the element type).
7. A zero constant is accepted anywhere; a non-zero constant traps only at len.
8. The skip branch leaves code generation state as it was.
9. Every way of writing an element goes through `vstore`.
10. No check is needed in code that is never run.

**Checked by.**
1. NOTHING: one slot, overwritten by `slice_index` (the report).
2. 343-344 (r, vr, offset, symbol, basic type); relies on temporary vregs not being reused: NOTHING states that. Reset per function: `ubsan.c` line 1378.
3. `yasc_slices.c: index_operand` (228-229, `gv` of a non-constant).
4. `yasc_slices.c: slice_fix` (139-141 skips the copy for a local whose address is not taken so far): partial.
5. 379 (`gv`), 354 (the copy that is converted).
6. 367-368, 356.
7. 369-377, 395-398.
8. 401-406.
9. NOTHING (inline asm outputs, writes through `&s[i]` or `s.ptr`).
10. 365.

**Tried.**
- 2: no program aimed at it.
- 3: index changed by the right side through `inout`, a local copy and the parameter itself (`ixlocal.c`, `ixparam.c`), and a global (`ixmod.c`): all trap.
- 4: nothing run.
- 5-8: `++d[i]`, a value of 256, a volatile element, `c && v` (`incr.c`, `zero.c`, `vol.c`, `ternary.c`): as expected.
- 9: nothing run.

**Open.**  Lines 385-393 and 397 never ran (385-393 need `ix == len` to fold to a constant; no program found or tried for that). 372-376 ran only in `zero.c`. Conditions 2, 4 and 9 are not attacked. Non-integer element types were not tried.

## `yasc_slices_reset`

- hash: bfa26d8c41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears the interned slice-node list.

**Needs.**  none beyond the types

**Checked by.**  Called from state.c error/finish reset, after the pools are freed (state.c:530).

**Tried.**  n/a

**Open.**  nothing

## `type_is_slice`

- hash: 3276150c31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a 64-bit unsigned-ish type whose ref is a slice node.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `slice_elem`

- hash: 0da174e39b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the element type of a slice node.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `slice_sentinel`

- hash: a48949b30b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the slice is [:0].

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `slice_type`

- hash: 0f7e830eac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Interns a slice node for (elem type without storage, sentinel) and sets *type to it.

**Needs.**  1. same elem type+ref+sentinel gives the same node
2. elem qualifiers stay part of the key
3. nodes outlive every use until reset

**Checked by.**  1,2: line 67 compares t, ref and c (t keeps const/volatile, only storage is dropped, line 65).
3: NOTHING in this function; yasc_slices_reset at state.c:530.

**Tried.**  a1, a2: nested and const slices ran; a1 same. a2 gives o0 only because its third `// expect:` line is wrong: `idx(gs, 1)` reads ci[1] = 2, tcc prints 2 at every level, the expect line says 1 (not a bug). Struct elems compare by ref, fine.

**Open.**  nothing

## `yasc_slice_wrap`

- hash: cb420302ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wraps the declarator's type in a slice node after validating the element.

**Needs.**  1. element is sized, not void/func/VLA/bitfield
2. a sentinel slice holds a non-array integer
3. quals apply to the slice not the elem

**Checked by.**  1: line 87. 2: line 92. 3: line 99.

**Tried.**  a1 ran the happy path; error lines 89-90, 94-95 not reached.

**Open.**  nothing

## `yasc_slice_to_str`

- hash: c43bcbec84
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Prints [] / [:0] prefix with const/volatile, then the element type.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `yasc_slice_misuse`

- hash: 72b0b62c86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Raises the misuse error.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Error-only: no valid program reaches it, so no judge run counts it (verdicts: did not run). Run by hand (verifier, claude-opus-5-5): `#pragma yasc` with `(int)(s + 1)` (op.c:909) and `(int)s` (cast.c:522) on a `[]int s`: tcc stops with this error at both, as intended.

**Open.**  nothing

## `as_u64`

- hash: 46e697c630
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Retypes vtop as unsigned 64-bit, keeping volatile.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `slice_fix`

- hash: 2e6d9c9472
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Makes vtop a slice that can be read twice: a plain local stays, anything else is stored to an anonymous 8-byte local.

**Needs.**  1. a local variable is read twice safely
2. an address-taken or volatile one is copied
3. the copy gets a vreg of 64-bit type

**Checked by.**  1: lines 139-141. 2: same lines. 3: lines 142-149.

**Tried.**  a1 (volatile slice) and a3 ran; lines 140-141 only partly.

**Open.**  nothing

## `push_len`

- hash: a4a1f98ac4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes the len half: sv >> 32 as unsigned int.

**Needs.**  sv has been fixed (readable twice)

**Checked by.**  slice_fix by callers

**Tried.**  a1, a2 ran; a1 same, a2 o0 from a wrong expect line (see slice_type), the values agree with the source.

**Open.**  nothing

## `push_ptr`

- hash: a211b4a062
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes the ptr half: low 32 bits cast to a view pointer of elem.

**Needs.**  sv has been fixed

**Checked by.**  slice_fix by callers

**Tried.**  a1, a2 ran; a1 same, a2 o0 from a wrong expect line (see slice_type), the values agree with the source.

**Open.**  nothing

## `array_decay`

- hash: 5e9e17df7f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns an array on vtop into a view pointer to its first element.

**Needs.**  vtop is an array; an lvalue's address can be taken

**Checked by.**  caller

**Tried.**  a1, a2 ran, line 192 (non-lvalue array) not reached.

**Open.**  nothing

## `make_slice`

- hash: 704268784c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Combines ptr and len on the stack into a 64-bit slice value, or a folded constant in static initializers.

**Needs.**  1. len is truncated to 32 bits consistently
2. static path: ptr is a symbol+addend, len a plain constant
3. static path keeps c.i addend within 32 bits

**Checked by.**  1: line 216-218 (ptr, line 212-216). 2: lines 203-204. 3: line 208 casts the addend to uint32.

**Tried.**  a1, a3 ran the runtime path (same); the static path 204-210 ran in neither. a2 has a static slice (`static []const int gs = ci;`) that should take it, but its verdict is o0 (a wrong expect line), so the judge gave no line count for it.

**Open.**  nothing

## `index_operand`

- hash: e01888a3e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Checks vtop is an integer index, casts it to unsigned int, puts it in a register.

**Needs.**  1. the index is an integer
2. an index wider than 32 bits is not silently wrapped

**Checked by.**  1: line 225. 2: NOTHING; line 227 casts to unsigned int.

**Tried.**  a3: idx(s, 0x100000001LL) with len 3 returns s[1] at all levels, no trap; verdict was same, so no hit to report. Possible missing bounds condition for 64-bit indexes; may be by design.

**Open.**  64-bit index wrap, see Tried.

## `push_nonzero`

- hash: 08a2cd25f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Pushes a copy of vtop converted to the element type and compared `!= 0`; the original stays below, unconverted.

**Needs.**
1. The comparison is on the value as stored: the cast truncates to the element type (256 into a char, 65536 into a short, 2^32 into an int give 0), so no false trap.
2. A float or double value converts to the element type before the test (0.5 into an int slice is 0).
3. The value is read once: a call, a volatile load or a condition is not evaluated a second time by the copy.
4. The copy does not disturb the original: vtop still holds the value the store uses.
5. A constant folds, so `vtop->c.i` is valid when the caller reads it (a 64-bit constant cast to a narrower type).
6. A diagnostic from the cast is not printed twice (fe_conv_quiet).

**Checked by.**
1. 355-356: gen_cast to `et` before the compare (a1.c, c1.c, c4.c).
2. 356: the same cast (c3.c, f1.c p2).
3. yasc_sentinel_store 379: gv() before the copy (callers 391, 403); at 354 the copy is a register (f1.c p1, p6).
4. 354: vpushv copies the SValue; gen_cast works on the copy (g1.c p8).
5. 356-359: gen_op folds constants (c4.c, a1.c putc_k).
6. 355, 357: fe_conv_quiet++/--.

**Tried.**
- a1.c, c1-c4.c: 256 into unsigned char, 65536 into short, 2^32 into int (variable and constant), 0.5 into int: no false trap; a real non-zero at len still traps.
- f1.c (up to p7; see below), f2.c, g1.c: call, volatile, a<b, a&&b, ?:, +=, ++, `x+255+1`, `(short)(x<<15)`: no false trap and no missed trap.
- Float elements are refused by yasc (a [:0] slice holds integers), so float and pointer element types are out of reach. a2.c (float/double/pointer [:0] slices) is judged `error` for that: the intended diagnostic, not a bug.
- Verification (claude-opus-5-5): b1.c, b2.c, b3.c, d1.c, e1.c, e2.c, e3.c are `o0` (rc 1, no output) because the program is wrong, not tcc: `s[0:2:0]` / `n[0:2:0]` on `{1, 2, 3}` reads base[2] == 3 and traps at the slice (yasc_slices.c slice_of, "base[b] is read and must be a zero"). With `{1, 2, 0}` all seven print their `// expect:` output at -O0 and -O1. f1.c is `o0` (7 of 8 lines, rc 1) because p8 first stores 128 at len, a correct trap; with x = 0 it prints all 8 lines at -O0 and -O1. No bug.

**Open.**  The caller's other paths (a note lost by a later index) are the open report yasc-sentinel-store-check-lost-after-rhs-index.md; not looked at here. Not run at -O1/-O2 beyond the judge's levels; the function runs in the front end only.

## `same_lvalue`

- hash: 3dfe1b059a
- status: draft
- report: yasc-sentinel-store-check-lost-after-rhs-index.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True when two stack lvalues have the same r, vr, c.i, sym and base type; yasc_sentinel_store uses it to decide whether the store target is the element last noted by slice_index.

**Needs.**
1. Equal only when both name the same object (no false match from a stale note: the note is never cleared until function start).
2. The note's lvalue is still the one on the stack when the store is made (no false "different").
3. Qualifiers/size: the btype compare is enough to tell a char from an int view of the same address (type size).
4. Aliases: two symbols for one object are "different" (sym compared as identity).
5. Struct/bitfield lvalues: bit position not compared (VT_BITFIELD, type.ref).

**Checked by.**
1. NOTHING by line 343 alone; in practice vregs are fresh per indexing, and folded-constant addresses do not occur (line 344 never ran in a1/a2/b2, so r/vr/sym differ earlier).
2. NOTHING: the single sentinel_note is overwritten by any later [:0] index (open report, yasc-sentinel-store-check-lost-after-rhs-index.md).
3. line 344 (btype only; elements of a [:0] slice have one type, so the note type fixes it).
4. NOTHING (alias symbols never reach the note: slice elements go through a vreg pointer).
5. NOTHING (elements of a slice are never bitfields).

**Tried.**
- 2: known report; not reproduced.
- 1: out/a1.c, a2.c, a3.c (global array, constant/variable index, plain store after a noted read), out/b1.c, b2.c (local array, `*(&s[i])`, `char *p=&s[i]`; plain buf[i] store after a noted read): all "same", no false match, no false trap.
- 4, 5: not attacked (no path found by reading).

**Open.**  Weak: five lines, line 344 ran only in a3.c and b1.c (verifier: judge coverage). Whether the match fails for a folded constant address (a global slice with constant index) was not reached: the compiler did not fold in my programs. Only 5 programs were run.

## `slice_index`

- hash: 595b876b7c
- status: draft
- report: yasc-slice-index-64bit-index-truncated.md, yasc-sentinel-store-check-lost-after-rhs-index.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Turns `slice[index]` into an lvalue of the element: checks index <u len (<=u len for a [:0] slice), traps otherwise, and notes the element for the sentinel store check.

**Needs.**
1. The index is the whole index value (a wider integer is not cut before the check).
2. A negative index becomes a huge unsigned value and traps.
3. ptr and len are read from the same slice value (slice_fix copy, or an unchanging local).
4. The slice value is not changed between the check and the element address (index side effects).
5. The check is `>=u len`, or `>u len` only for a sentinel slice; the trap is not elided.
6. Element address = ptr + index scaled by the element size, whatever the index type's width.
7. A sentinel note is set for a non-const [:0] element, and is the one the following store sees.

**Checked by.**
1. NOTHING
2. yasc_slices.c:227 (cast to unsigned) and 422 (UGE/UGT)
3. yasc_slices.c:134 slice_fix (418)
4. NOTHING (the slice is read after the index expression is evaluated; C order is unspecified, not judged)
5. yasc_slices.c:422, fe_trap_if
6. yasc_slices.c:426 gen_op('+') on the typed view pointer
7. yasc_slices.c:432-437 (the open report: a note overwritten by a second index on the right side)

**Tried.**
1. out/a1.c: long long index 2^32+2 on a len-4 slice: no trap, element 2 read: new bug slice-index-64bit-index-truncated.md
5. out/a4.c, out/b1.c: volatile slice, uchar/schar/short index types, sentinel index == len read: values right (my first expectations were wrong, tcc matched C)
6. out/b1.c: struct element of 12 bytes with uchar/schar/ushort indices: right address.
4. out/a2.c: `s[(s = t, k)]` reads the new slice; unspecified order in C, not counted (o0 verdict: the stated values assume one order, and g's `s[i++] = s[i]` is unsequenced UB; not a bug).
- out/a4.c, out/b1.c o0 verdicts: the stated expect lines were wrong (a4 g gives 11, b1 f gives 15), tcc is right.
- out/a3.c: error "static short [4] to [:0]const short: only a string literal is known to end in a zero": the documented yasc rule (an array is not a [:0] slice), not a bug.

**Open.**  Only 8 programs ran; trapping paths (rc of a trap) and negative indices were not judged (b2.c/b3.c were rejected for lack of expect lines). The sentinel store check lives in vstore, not reviewed. The yasc rule on index order was not looked up.

## `slice_of`

- hash: d5ad45b725
- status: draft
- report: yasc-sentinel-store-check-lost-after-rhs-index.md, yasc-static-slice-init-bounds-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  `base[a:b]` / `base[a:b:0]` / `base[a:]`: checks b <= len (b < len when base[b] is read), a <= b, then returns a slice (ptr+a, b-a), the [:0] type when terminated or the tail of a [:0] base.

**Needs.**
1. a, b converted to unsigned int; a, b, len, base stay valid while b's expression runs (calls, ?:, &&)
2. b <= len (b < len for `:0` on a non-[:0] base), as unsigned
3. a <= b, as unsigned
4. base[b] == 0 is tested after the b check (never an out-of-range read), with the element's own width
5. sentinel only when `:0` or open end on a [:0] base
6. vstack leaves exactly one value (rott/pop)
7. static initializers: conditions 2, 3, 4 hold at compile time
8. VLA / unknown-length array / pointer bases need an explicit end and have no length check

**Checked by.**
1. 227, 228-229 (index_operand); copies of a/b/len are vreg-based
2. 515-521
3. 522-525
4. 541-552 after 519
5. 457, 507
6. 565-568
7. NOTHING
8. 462-463, 472-473 (pointer length is by design unchecked)

**Tried.**
- 7: out/s5.c, out/s6.c: garr[2:9], garr[4:2], gz[0:2:0] with gz[2]='c' in static initializers are all accepted (new bug, static-slice-init-bounds-unchecked.md; s5 judged `o0` only because its stated output lists one line, s6 `same`: both compile, which is the defect)
- 1: out/s1.c: calls, ?: and && in b, slice returned by call as base, VLA base, 2D array rows: all right
- 2-5: out/s2.c (llong/short elements, [:0] base tails, b == len on [:0] base), out/s3.c (trap at b > len), out/s4.c, out/s7.c (a=b=len, b=0xffffffff traps): right

**Open.**  Lines 462-466, 478-480 (error paths) not reached; a base modified inside b's expression not tried; the known sentinel-store report concerns slice_index, not this function.
