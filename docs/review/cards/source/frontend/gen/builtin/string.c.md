# source/frontend/gen/builtin/string.c

## `unary_funcall_opt_string_builtins`

- hash: a729e08dea
- status: draft
- report: strlen-fold-result-type-int.md, string-fold-reads-unrelocated-const-bytes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Replaces a call to a string/memory function, recognised by name, with a folded constant, a pointer into a
constant string, or a call to a `__tcc_*` helper.

**Needs.**
1. The callee is the library function: name and signature.
2. A folded value has the call's declared type.
3. Bytes read at compile time are the bytes at run time: not writable, not tentative.
4. No relocation changes those bytes.
5. The definition read cannot be replaced at link time (weak).
6. A fold reads no further than the object and than the call would.
7. Dropping the call keeps every side effect of the arguments, volatile reads included.
8. Re-emitted parameters hold the same values as the original ones.
9. memchr's folded result is an address (not a load) with the declared pointer type.
10. The helper call returns the declared type and acts as the library function.
11. -fno-builtin and -fno-builtin-NAME are honoured.

**Checked by.**
1. Name: string.c:445; static or NO_BUILTIN_ALL: call.c:1852-1854. Signature: NOTHING.
2. Redirects: string.c:654, 626. Folds (strlen): NOTHING (string.c:769 pushes int).
3. string.c:48, 61.
4. NOTHING.
5. NOTHING.
6. string.c:81-85, 487-488, 508, 547.
7. Argument code stays (call.c:155-170). A volatile lvalue read only by the NOPed parameter: NOTHING.
8. call.c: tcc_ir_codegen_cmp_jmp_set before the save; otherwise attacked only.
9. string.c:41-47, 562.
10. string.c:626, 654-664, 743-744.
11. -fno-builtin: call.c:1853. Per-name form: NOTHING.

**Tried.**
- 1: out/idx.c, a user's `index` -> "o0", wrong at every level: known, docs/bugs/string-calls-redirects-user-posix-named-functions.md (its frontend part).
- 2: out/lentype.c -> "o0", wrong at every level (strlen-fold-result-type-int.md). out/lenhit.c (via inline wrapper) -> missed.
- 4: out/reloc.c -> "o0", wrong at every level (string-fold-reads-unrelocated-const-bytes.md). out/relochit.c, out/reloc0.c -> missed.
- 5: not run: needs two translation units; out/weak.c written, never judged.
- 7: out/vol.c disassembly: `strncmp(a, vp, 0)` with `char *volatile vp` emits no read of vp (not judgeable).
- 8: out/args.c (bitfield, comparison, ?: arguments), out/addr.c, out/nest.c -> same.
- 6, 9: out/chr.c, out/sret.c -> same.
- 10: out/loop.c, out/mv.c, out/nest.c -> same.
- 11: per-name option not run.

**Open.**
- Three real defects (1, 2, 4) differ already at -O0: 1 is filed (string-calls-redirects-user-posix-named-functions.md), 2 and 4 have reports in this pack.
- The __builtin_memcmp_eq folds (string.c:495-515) never ran.
- Needs 5, 7, 11 are from reading (7 also from disassembly), not from a judged program.

## `gen_inline_abs_from_vtop`

- hash: c7d9a53b3b
- status: draft
- report: abs-builtin-argument-not-converted.md, abs-builtin-bitfield-operand-not-extracted.md, abs-builtin-unsigned-constant-loses-long.md, abs-builtin-volatile-operand-read-twice.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Replaces the value on top of the stack by its absolute value: folded if constant, a helper call if 64-bit or unsigned, else `(x ^ (x>>31)) - (x>>31)`.

**Needs.**
1. The operand has the builtin's parameter type (width, signedness, integer class).
2. `shift_amount` matches that type.
3. The result type is the builtin's return type, the same on the folded and run-time paths.
4. An operand passed to a helper is a plain value (bit-field extracted).
5. The operand is read exactly once (volatile).
6. A pending compare/jump operand is materialised before it is duplicated or passed.
7. Folding applies only to a true constant, not a symbol address or lvalue.
8. Folding wraps at the minimum value.
9. Values live across the helper call, including address-taken ones, stay correct.

**Checked by.**
1. Builtin path: NOTHING. Library path: string.c builtin_abs_decl_matches (declaration only; the conversion of saved args was not read).
2. primary.c:597 and string.c:423, from the argument's type, so only as good as 1.
3. NOTHING (lines 302, 338, 380).
4. NOTHING.
5. NOTHING (line 399 duplicates the lvalue, so it is loaded twice).
6. primary.c:595 for VT_CMP; library path not read.
7. string.c:286.
8. string.c:293, 298 unsigned negation; 309, 314 negate signed (UB in the compiler itself, worked in practice).
9. IR call handling; no line here.

**Tried.**
- 1: o0 at every level (llabs_int, uabs_narrow, const_float). 4 also misc.c line 3. 3: o0 (const_type). 4: o0 (bf64, bfu).
- 5: `armv8m-tcc -O1` on `__builtin_labs(*volatile_p)` emits two `ldr` (out/vol.c; the judge rejects it, no main). Real defect, shown by disassembly: report abs-builtin-volatile-operand-read-twice.md.
- 6: `abs(c > 3)`, `abs(c && *p)`, `__builtin_labs(a && b)`: output matched in misc.c apart from the bit-field line.
- 8: static initialisers, case labels, `ullabs(LLONG_MIN)`: same (consts.c).
- 9: address-taken parameters, global changed by a call, nested llabs: same (press.c).

**Open.** `__builtin_abs` (primary.c:557, a separate copy) was not run. The nocode_wanted path was only lightly exercised (sizeof, `if (0)`).

## `is_zero_length_builtin_compare`

- hash: ca46043b12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the value is a plain integer constant (no lvalue, no symbol) equal to 0.

**Needs.**
1. sv is a bare constant, not an lvalue or symbol address
2. c.i == 0 means the n argument is 0 (as size_t)

**Checked by.**
1. line 93 mask test
2. line 93 (c.i is 64-bit; a long long 2^32 is non-zero here and falls on to the generic path, which truncates to 0 and folds to 0 - same answer)

**Tried.**  none needed

**Open.**  Trivial: a 'no' answer only sends the call to the generic fold path.

## `try_get_constant_size_t`

- hash: 0106f18cbb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Extracts a constant integer argument as size_t; returns 0 for non-constants.

**Needs.**
1. sv non-null, constant, not lvalue/symbol
2. truncation of c.i to size_t equals the conversion the call would do

**Checked by.**
1. lines 98, 101
2. line 104 cast; matches the implicit conversion to size_t (checked with 3.0, -1, 0x100000003ULL in a1.c, results agree with hosts)

**Tried.**  none

**Open.**  Host-size artefact: 0x100000000ULL strncmp differs from the 64-bit host only because size_t is 32 bit on ARM (not a bug).

## `try_get_constant_uchar`

- hash: 0a6a7568bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Extracts a constant integer as unsigned char; returns 0 for non-constants.

**Needs.**
1. sv non-null, constant, not lvalue/symbol
2. truncation to unsigned char equals memchr's conversion of c

**Checked by.**
1. lines 110, 113
2. line 116 cast; memchr('c'+256), memchr(99.0), memchr(-157) agree with hosts (a1.c)

**Tried.**  none

**Open.**  none

## `fold_builtin_strcmp_result`

- hash: e0ccaffa0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes strcmp of two constant strings as the byte difference (unsigned chars).

**Needs.**
1. both strings NUL-terminated
2. comparison uses unsigned bytes
3. sign matches the runtime strcmp (magnitude is unspecified)

**Checked by.**
1. caller try_get_constant_string guarantees terminators
2. lines 122, 130
3. same lines

**Tried.**  none

**Open.**  strcmp("a\xff","a\x01") > 0 agrees (a2.c). Magnitude of result vs runtime __tcc_strcmp not compared (unspecified by C).

## `fold_builtin_strncmp_result`

- hash: 54614bc232
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes strncmp of two constant strings for count n.

**Needs.**
1. n==0 gives 0 without reading
2. stops at NUL in both
3. reads at most n bytes, unsigned

**Checked by.**
1. line 135
2. line 142
3. lines 138,140-141

**Tried.**  none

**Open.**  Embedded NUL, n beyond length, 0xff vs 'a', n==0 in a2.c all agree.

## `fold_builtin_memcmp_result`

- hash: 7795a36e77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes memcmp of two constant buffers of n bytes, unsigned difference.

**Needs.**
1. n bytes readable in both
2. compares through NULs
3. unsigned compare

**Checked by.**
1. caller (line 487-488) n_const <= len+1 for both
2. loop 153-159 has no NUL stop
3. lines 155-156

**Tried.**  none

**Open.**  memcmp with embedded NUL and 0xff agree (a2.c). Caller's len+1 bound relies on try_get_constant_string returning the true object length (open report string-fold-reads-unrelocated-const-bytes covers const objects).

## `fold_builtin_memchr_offset`

- hash: ea56f7a7f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the first byte equal to c among the first n bytes; offset or -1; always returns 1 (0 only for null out).

**Needs.**
1. n bytes readable
2. c already unsigned char
3. scan includes NUL

**Checked by.**
1. caller line 547 n_const <= len+1
2. caller try_get_constant_uchar
3. loop 171-178 no NUL stop

**Tried.**  none

**Open.**  memchr hit/miss, NUL needle, byte after embedded NUL checked (a1.c, a2.c); all agree.

## `get_builtin_abs_info`

- hash: bd67b36320
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a function name to 'is an abs builtin' and sets is_unsigned for the u* names.

**Needs.**
1. name is exactly one of the listed names
2. is_unsigned is set only for u* names

**Checked by.**
1. strcmp at 188-193
2. lines 186, 195

**Tried.**  none

**Open.**  Whether the callee really is the libc function is checked by the caller (builtin_abs_decl_match, call.c); not reviewed.

## `try_inline_builtin_call`

- hash: 8b0cb2c94c
- status: draft
- report: abs-builtin-argument-not-converted.md, abs-builtin-bitfield-operand-not-extracted.md, abs-builtin-volatile-operand-read-twice.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes an inline abs of args[0] onto the value stack for abs-family builtins; returns 1 if done.

**Needs.**
1. exactly one argument
2. the argument is converted to the parameter type
3. argument without side effects / evaluated once
4. bit-field operands extracted
5. width chosen from the argument type (63 for long long)

**Checked by.**
1. line 416
2. NOTHING
3. NOTHING
4. NOTHING
5. line 422-423 (uses the unconverted arg type)

**Tried.**  2-4: open reports cover them; not reproduced as instructed. Constant labs/llabs/abs in a2.c agree.

**Open.**  Item 5 follows from 2: a differently typed argument picks the width of the argument rather than of the parameter.
