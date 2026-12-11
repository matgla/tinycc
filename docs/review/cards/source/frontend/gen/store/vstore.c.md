# source/frontend/gen/store/vstore.c

## `type_has_volatile`

- hash: 5587009c04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if the type, a struct member (recursively) or an array element is volatile-qualified, or nesting exceeds 64; else 0.

**Needs.**
1. Every volatile qualifier reachable by value is found (struct members, array elements).
2. Recursion terminates.
3. Pointers are not followed (pointee volatility is not the object's).

**Checked by.**
1. vstore.c:45, 54-62 (struct via sym_first, array via ref->type).
2. vstore.c:51 depth cap, errs to volatile (safe).
3. vstore.c:61 only VT_ARRAY pointers followed.

**Tried.**  a.c: struct holding an array of structs with a volatile member, copied twice via pointer: same at all levels (12 of 14 lines ran).

**Open.**  Union members and bit-fields not tried separately; they use the same member walk.

## `vstore_w1c_begin`

- hash: 966c39d974
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a heap note of the write-1-to-clear register words and fields touched by a volatile store (or a volatile struct read), or NULL if none.

**Needs.**
1. Note only for a volatile destination, or volatile struct source, with the warning on.
2. Word count bounded by IR_W1C_WORDS; field count bounded.
3. Note freed when no w1c bits are found.
4. A size of 0 or unknown gives at least one word.

**Checked by.**
1. vstore.c:75-78.
2. vstore.c:81, 87, 97 (nf < IR_W1C_WORDS); the callee bounds *nf at 8 (unary.c).
3. vstore.c:103-107.
4. vstore.c:81 (size <= 4 gives 1).

**Tried.**  Reading only; the judge's w1c path did not run in a.c (no register types). opus_w1.c (diag mode, yasc `w1c` fields: `g->status |= 4`, a union image written back with irq kept, and with irq cleared): 26 of 26 lines ran, the expected errors at every level (opus verification).

**Open.**  Diagnostic behaviour with real `register` structs was not exercised.

## `vstore_w1c_end`

- hash: 7fa0544665
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Completes the note with the IR range and line, hands it to the IR and frees it.

**Needs.**  none beyond the types (the note is non-NULL, owned by the caller).

**Checked by.**  vstore.c:184 (the caller calls it only when w1c is non-NULL).

**Tried.**  opus_w1.c: 6 of 6 lines ran, same diagnostics at every level (opus verification).

**Open.**  nothing.

## `vstore_ro_kind`

- hash: 3ed005c3d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For the lifetime check, classifies a store destination: LT_RO_LOCAL (a plain local view pointer to non-const), LT_RO_CONSTDEST (memory taking a read-only value) or 0.

**Needs.**
1. The destination is an lvalue.
2. A local variable is told apart from memory.
3. A pointer type has a ref before its target is read.
4. Only used when the lifetime check is active (diagnostic only; no code depends on it).

**Checked by.**
1. vstore.c:129.
2. vstore.c:131.
3. vstore.c:132 (!d->type.ref returns early).
4. vstore.c:173 (tcc_ir_lt_active).

**Tried.**  a.c did not reach it (needs -Wlifetime and yasc). opus_w1.c (`// diag: -Wlifetime`, yasc local pointers stored and stored through): 9 of 11 lines ran (not 130, 138), no false diagnostic at any level (opus verification).

**Open.**  A wrong answer can only give a wrong or missing lifetime warning; not exercised.

## `vstore`

- hash: b382f1aaa4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lowers `*vtop-1 = vtop`: runs the yasc store notes, calls vstore_value, then records the emitted IR range for the w1c, read-only, owned and borrows(member) checks.

**Needs.**
1. Notes are made around exactly the IR that vstore_value emits (from/next_instruction_index).
2. The saved yasc_ro_* state is restored.
3. The w1c note is freed on every path.
4. vtop[-1] is read before vstore_value pops the stack.

**Checked by.**
1. vstore.c:167, 176, 180-190.
2. vstore.c:174-175, 183.
3. vstore.c:184-185 (always reaches the end; no early return).
4. vstore.c:155-173 read vtop[-1] before vstore_value at 176.

**Tried.**  a.c (struct copies): 20 of 33 lines ran, same at all levels. The diagnostic notes were not reached.

**Open.**  The yasc/lifetime branches (147-151, 156-158, 179-190) were not exercised.

## `vstore_value`

- hash: f472036f34
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls vstore_value_1 with a fresh const-init snapshot slot, frees it and restores the outer one.

**Needs.**  The nested store's snapshot does not clobber the outer one; the snapshot is freed once.

**Checked by.**  vstore.c:203-207 (save, NULL, free, restore).

**Tried.**  a.c: all 7 lines ran, same at all levels.

**Open.**  Whether vstore_value_1 can longjmp past the free was not looked at.
