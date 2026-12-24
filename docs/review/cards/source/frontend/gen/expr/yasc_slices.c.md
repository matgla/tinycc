# source/frontend/gen/expr/yasc_slices.c

## `yasc_sentinel_store`

- hash: bac2eb390b
- status: draft
- report: yasc-sentinel-store-check-lost-after-rhs-index.md
- by: Antigravity, 2026-12-15
- kind: rewrites+reports

**Says.**  When `vstore` writes to an element lvalue recorded by `slice_index` on a mutable `[:0]` slice, emits a runtime trap (or compile error for constant `s[s.len]`) if `ix == base.len` and the converted value `(et)v` is nonzero.

**Needs.**
1. Only activates when `vtop[-1]` matches the recorded `sentinel_note.elem` and code is being emitted (`!nocode_wanted && ir`).
2. A value that converts to zero in element type `et` is allowed anywhere (`0..len`) without extra checks.
3. A non-constant RHS `v` is materialized once (`gv`) before the `ix == len` branch so side effects/volatile reads execute once.
4. Any `[:0]` slice indexing inside the RHS expression must not erase the LHS `sentinel_note` before `vstore` runs.

**Checked by.**
1. `yasc_slices.c:365`.
2. `yasc_slices.c:370-377`.
3. `yasc_slices.c:379`.
4. NOTHING (open report `yasc-sentinel-store-check-lost-after-rhs-index.md`).

**Tried.**
- Tested `out/probe.yc` (`s[s.len] = 0`, `s[i] = v`, `s[i] += 1`, `s[i] = (a < b) ? 'A' : 'B'`) and `out/p_sentinel_trap.yc` (`put(s, 2, 'Z')`, `// expect-rc: 1`).

**Open.**  Nothing beyond `yasc-sentinel-store-check-lost-after-rhs-index.md`.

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

## `elem_converts`

- hash: 565e99cc0c
- status: draft
- report: yasc-slice-elem-converts-ignores-ptr-qualifiers.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns nonzero when an element of slice/array type `s` can be viewed as an element of slice type `d` (compatible base type, `d` only adding `const` or `volatile`).

**Needs.**
1. `d` and `s` are identical types up to top-level `const`/`volatile`, including compatible pointed-to types and array bounds.
2. `d` does not drop `const` or `volatile` present on `s` itself (`((s->t & ~d->t) & (VT_CONSTANT | VT_VOLATILE)) == 0`).
3. When `d` and `s` are pointer types in yasc, inner yasc pointer qualifiers (`YASC_MAYBE` `?`, `YASC_OWNED`, `YASC_VIEW`, `YASC_RESTRICT`, `YASC_BORROWS`) are preserved / obey assignability (`?` never goes to non-`?`; non-`?` never goes to mutable `?`; `view` never goes to `owned` and vice versa).

**Checked by.**
1. `yasc_slices.c:239` (`compare_types(d, s, 1)`).
2. `yasc_slices.c:241`.
3. NOTHING (`compare_types` ignores `YASC_MAYBE`, `YASC_OWNED`, `YASC_VIEW`, `YASC_RESTRICT`; `yasc_inner_maybe_check` and `yasc_verify_assign` in `assign_check.c` only run for `dbt == VT_PTR`, not slices).

**Tried.**
- Tested `out/p_maybe_slice.yc` (`[]const char *?view` -> `[]const char *view`) with `armv8m-tcc -Wlifetime -c`: compiled with `rc=0` and zero warnings (missing `-Wlifetime` diagnostic).
- Tested `out/p_owned_slice.yc` (`int *view[1]` -> `[]int *owned`) with `armv8m-tcc -Wlifetime -c`: compiled with `rc=0` and zero warnings (missing `-Wlifetime` diagnostic; allows `free` on borrowed stack pointer).

**Open.**  Candidate bug filed in `CANDIDATES.md` (`elem_converts` ignores yasc pointer qualifiers on slice elements).

## `yasc_slice_assign`

- hash: 9ba2c66794
- status: draft
- report: yasc-static-slice-nul-string-length-includes-terminator.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks and converts `vtop` to `dt` when either is a slice: allows identical or `elem_converts`-compatible slices (without gaining `[:0]`), fixed-size non-VLA arrays to slices (treating exact string literals as `[:0]`-capable of length `slen`), and rejects all other slice conversions.

**Needs.**
1. If neither `dt` nor `st` is a slice, returns immediately without modifying `vtop`.
2. If `st` is a slice and `dt` is not, only `void` is allowed; all other target types error.
3. If both are slices, `elem_converts(slice_elem(dt), slice_elem(st))` holds and a non-sentinel `[]T` is not converted to `[:0]T`.
4. If `st` is an array converting to a slice, `st` is a non-VLA known-size array (`!(st->t & VT_VLA) && st->ref && st->ref->c >= 0`), `elem_converts` holds, and `[:0]T` only accepts a string literal (length `slen` without trailing NUL) while any other array gives length `st->ref->c`.
5. String literals with embedded NUL bytes (`"a\0b"`) in static initializers are recognized as string literals just like in functions (`n = slen = st->ref->c - 1`).

**Checked by.**
1. `yasc_slices.c:250-252`.
2. `yasc_slices.c:255-260`.
3. `yasc_slices.c:263-268` (relies on `elem_converts` at 265).
4. `yasc_slices.c:270-288` (relies on `elem_converts` at 270; calls `array_decay` + `make_slice`).
5. NOTHING (`yasc_slices.c:277` gates `(vtop->sym->ymod & SYM_STR_LITERAL)` on `NOSTATIC_WANTED`, so in a static initializer `"a\0b"` falls back to `try_get_constant_string`, which stops at the first `\0` at index 1).

**Tried.**
- Tested `out/p_static_nul_str.yc` (`static const []const char s_static = "a\0b";` vs local `[]const char s_local = "a\0b";`) with `armv8m-tcc -c` and `arm-none-eabi-objdump -sr`: `.rodata` holds length `4` for `s_static` instead of `3`; `static const [:0]const char s = "a\0b";` is rejected with `const char [4] to [:0]const char: only a string literal is known to end in a zero`.
- Tested `out/probe.yc` (`g_arr`, `g_str`, `zs -> cs`, `l_arr`).

**Open.**  Candidate bug filed in `CANDIDATES.md` (`NOSTATIC_WANTED` on line 277 breaks static string literals with embedded NUL); also relies on `elem_converts` (candidate bug on inner pointer qualifiers).

## `yasc_slice_member`

- hash: 183b9eb104
- status: draft
- report: lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Rewrites `s.ptr` or `s.len` on a slice `vtop` by spilling/fixing the slice once (`slice_fix`) and pushing its view pointer or unsigned length, rejecting any other member name.

**Needs.**
1. Only `.len` and `.ptr` are accepted; any other name errors.
2. `vtop` is fixed (`slice_fix`) so volatile or call-result slices are evaluated once before extracting `ptr`/`len`.
3. In non-IR / file-scope constant expressions (`sizeof(arr[0:2].len)` or `static unsigned n = arr[0:2].len`), extracting `.len` does not leak `vstack` or mutate `loc`.

**Checked by.**
1. `yasc_slices.c:304-309`.
2. `yasc_slices.c:311-318` (calls `slice_fix`, `push_len`/`push_ptr`, pops `sv`).
3. NOTHING (`slice_fix` unconditionally modifies `loc` and `push_len` calls `gen_op(TOK_SHR)` on `VT_CONST | VT_SYM`, hitting `lbuild` with `ir == NULL` which leaks 1 vstack entry — `lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md`).

**Tried.**
- Tested `out/probe.yc` (`g_str.len`, `vs.ptr[1]`, `vs.len`, `cs.len`).
- Tested `enum { N = sizeof(arr[0:2].len) };` and `static unsigned n = arr[0:2].len;` with `armv8m-tcc -c`: both fail with `error: internal compiler error: vstack leak (1)` (already tracked under `lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md`).

**Open.**  If `lbuild-without-ir-leaks-vstack-in-prototype-vla-bound.md` is fixed, `static unsigned n = arr[0:2].len;` would still fail unless `push_len` (or `yasc_slice_member`) extracts the packed high 32 bits from `VT_CONST | VT_SYM` without `TOK_SHR` or rejects non-constant slice expressions cleanly.

## `yasc_sentinel_reset`

- hash: 31c1502055
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Clears `yasc_sentinel_live` to 0 at the start of a function (`ubsan.c:ubsan_reset`).

**Needs.**  none beyond the types.

**Checked by.**  `yasc_slices.c:338` (`yasc_sentinel_live = 0;`).

**Tried.**  —

**Open.**  nothing.

## `yasc_subscript`

- hash: 16b9b09d3f
- status: draft
- report: yasc-slice-index-64bit-index-truncated.md, yasc-static-slice-init-bounds-unchecked.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Parses `x[a:b]`, `x[a:]`, `x[:b]`, `x[:]` (calling `slice_of`), or `s[i]` on a slice (calling `slice_index`), rejecting `i[s]` and returning 0 for plain C array/pointer subscripting.

**Needs.**
1. Recognizes omitted start `:` (`x[:b]`, `x[:]`) and pushes unsigned 0 before calling `slice_of(tok != ']')`.
2. After parsing start expression `gexpr()`, recognizes `:` and calls `slice_of(tok != ']')`.
3. Dispatches `s[i]` when base `vtop[-1]` is a slice (`slice_index`), and rejects `i[s]` when index `vtop` is a slice.
4. Leaves non-slice plain subscripts (`return 0`) with `base` and `index` intact on `vstack` for the caller.

**Checked by.**
1. `yasc_slices.c:576-583`.
2. `yasc_slices.c:585-591`.
3. `yasc_slices.c:593-600` (callees `slice_index` and `slice_of` have open reports `yasc-slice-index-64bit-index-truncated.md` and `yasc-static-slice-init-bounds-unchecked.md`).
4. `yasc_slices.c:601`.

**Tried.**
- Tested `out/probe.yc` (`s[:]`, `s[1:]`, `s[:2]`, `s[1:3]`, `p[0:n]`, `buf[0:3:0]`, `s[i]`, `vs[0]`) with `armv8m-tcc -c`.

**Open.**  Nothing beyond the open reports on `slice_index` and `slice_of`.
