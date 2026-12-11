# source/frontend/gen/value/rodata_rel.c

## `rodata_rel_qualifier`

- hash: ce43741b8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns VT_RODATA_REL on ARM, 0 elsewhere.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `rodata_rel_store_error`

- hash: 94ea5a1848
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Raises the fixed error that a __rodata_relative pointer is set only by a static initializer.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  out/c1.c (verifier, `// diag: -Wall`): an assignment to a static __rodata_relative pointer gets the error at -O0 and every level (judge `same`, 2 of 2 lines ran).

**Open.**  nothing

## `rodata_rel_check_targets`

- hash: e51cc87430
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Walks two pointed-to type chains in step and errors if __rodata_relative differs at any level, stopping at void or at the first non-pointer.

**Needs.**
1. Called with the pointee types (below the top level) of an address conversion, so the top-level flag is not compared (it is value-converted by rodata_rel_rvalue).
2. Both chains get the same flag test at every pointer level that both have.
3. void stops the walk (opaque).

**Checked by.**
1. assign_check.c:1153 passes type1/type2 (pointees).
2. line 64 per level; line 66-69 descends.
3. line 62.

**Tried.**  Matching conversions (out/a1.c, a2.c: pointers to __rodata_relative pointers, struct members, arrays) compiled and ran; the mismatch error lines 63-65 were not reached by any program (not a bug search target: a missing error would be a mismatch at a path not through assign_check, e.g. a cast-free ternary or comparison; not tried).

**Open.**  Callers other than assign_check (ternary, ==, function-pointer returns) were not examined; struct/function-parameter levels are not walked.

## `rodata_rel_rvalue`

- hash: 18504e4231
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns the __rodata_relative word lvalue at vtop into the pointer (base - 1 + w) & -(w != 0), typed as the pointer without the qualifier.

**Needs.**
1. The word is loaded exactly once (also if volatile), as unsigned int.
2. w == 0 gives NULL, w != 0 gives base + (w - 1).
3. Stack order after the vswap sequence is mask, value so '&' combines them.
4. Result type is the original pointer type minus the flag, no lvalue.

**Checked by.**
1. gv(RC_INT) line 86 loads before vdup, so the dup copies the register value.
2. lines 88-105 (NE, 0-x, base-1+w, &).
3. vswap at 92 and 94.
4. line 106.

**Tried.**  out/a1.c, a2.c: null, non-null, +offset, one-past-end, volatile, struct members, arrays, ?:, &&, comparisons at -O0..-O2: all agree with hosts (all 24 lines ran).

**Open.**  An object at base+0 with a negative addend would encode word 0 (see rodata_rel_init). Wider-than-int pointers not applicable (ARM).

## `rodata_rel_init`

- hash: fd6c30aa7a
- status: draft
- report: rodata-rel-const-tentative-in-bss.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Writes the 32-bit word for a __rodata_relative static initializer at SEC+C: 0 for a null constant, else an R_ARM_RODATA_OFF relocation with addend c.i+1 after checking the target.

**Needs.**
1. A non-symbol initializer is 0 (NULL); anything else is an error.
2. The target is not a function.
3. The target ends up in .rodata (const, or already placed there).
4. Word 0 is reserved for NULL, so sym+c.i+1 must be nonzero.
5. vtop is a constant address (no lvalue).

**Checked by.**
1. lines 116-122.
2. lines 124-125.
3. NOTHING for a const tentative: lines 129-135 accept it, but it is allocated in .bss (linker error). Lines 137-139 for placed symbols.
4. NOTHING (c.i = -1 on a symbol at the start wraps to 0, null).
5. initializer.c: init_putv's constant check (caller).

**Tried.**  3: out/b1.c, b2.c: valid program, link error, reported (rodata-rel-const-tentative-in-bss.md). 4: not run (the program forms a pointer before an object, UB in C so the hosts cannot judge it). a1.c/a2.c: tab, tab+2, tab+4, string literal, struct member, array init OK.

**Open.**  Condition 4; case 5 not exercised with a volatile or lvalue initializer.
