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

## `vstore_value_1`

- hash: 4df9ac0fd7
- status: draft
- report: complex-int-const-source-takes-dest-signedness.md, assign-value-names-local-read-after-call.md, assign-value-rereads-bitfield-or-struct.md, complex-conversion-through-pointer-reads-real-twice.md, sso-store-result-value-lost.md, complex-int-with-floating-operand-not-converted.md, complex-llong-const-op-const-lowered-as-scalar.md, defer-return-assignment-value-reads-variable-after-defers.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: rewrites+reports

**Says.**  Emits the IR that stores vtop into the lvalue vtop[-1] (scalar, bit-field, struct, complex), leaves the assignment's value on the stack and updates const-init / possibly-written facts.

**Needs.**
1. The value left on the stack is the stored value, unaffected by later writes to the destination.
2. A source is converted from its own type (width and signedness) to the destination's.
3. A complex conversion reaches both parts of any source (local, symbol, register address, register value).
4. A volatile side is accessed in full and never elided.
5. A copy split into chunks names no more alignment than the object has.
6. Source and destination treated as "the same slot" are the same object.
7. A skipped or inlined copy keeps the bytes a memmove would give (no partial overlap, address vreg not redefined).
8. const_init data of a tracked local is dropped whenever the local may be written.
9. A global that may be written is marked possibly_written.
10. A delayed char/short cast is resolved before the value is used or ASSIGNed.

**Checked by.**
1. 1499-1503 (volatile bit-field only); NOTHING for locals (1735, 1820), bit-fields (1507), structs, complex (784).
2. 329, 372/586-642, 1625; NOTHING for constant complex integers (557 takes the destination's signedness).
3. NOTHING (641 adds to c.i; see the pointer report).
4. 676-681, 799-807, 1312-1313, 1345; NOTHING for the self-copy elisions (828-832, 1307, 1332) and the constant complex path's elem_dst (388, takes a type without volatile).
5. 725, 740, 820-836, 1166, 1202 (by offset); NOTHING at type alignment (see the unit-copy report).
6. 1333 compares vr and c.i; 703, 921-922, 1261-1262, 1307, 1321 compare only c.i (NOTHING for vr).
7. 828-832 (same vr and c.i); NOTHING for a redefinition of the address vreg between the two evaluations.
8. 280-298, gaddrof, const_init_forget_all at loops/labels; escapes are open reports.
9. 309-316, and the & operator elsewhere (unary.c, indir.c).
10. 1619-1620, 1814-1815; narrow parameters are an open report.

**Tried.**
- 1: fails (asg.c, asg_local.c, asg_lval.c, v_casg.c for complex: o0). Through an inlined function it holds (v_inl.c: missed by the line count, right at every level).
- 2: fails for constants (cuns.c: o0); char/short/bit-field/bool/float/long long conversions and their assignment values (v_stores.c: same; sc.c: missed).
- 3: register-value complex sources from calls, float<->double and int (crv.c), constant floating complex to a global, through a pointer and to another element type, sums stored to each (v_cconst.c): same.
- 4: volatile complex local and struct across longjmp (vsj2.c): same. Self-copy of a volatile through a pointer: not observable on the hosts, not run.
- 6, 7: struct copies of 1-80 bytes, packed and not, locals/globals/pointers/by-value (shp.c): same; linked-list and struct-array pointer copies (misc.c): only the sso line differed (sso.c, the known sso-store-result-value-lost.md). Vectors, a VLA element, self-copies `*p = *p`, `t = t` (v_stores.c): same.
- 8: vector operands with a later write in a loop and after goto (cloop.c): missed; const_init_forget_all covers it by reading.
- 9: &g through ?: and through uintptr_t then an inline read (pw.c): missed.
- llong complex constants (cll.c): o0, but the known const-op-const report.
- int complex added to double complex (ci.c): o0, the known int-with-floating report (second way).

**Open.**
- Not reviewed closely: bcheck paths (219-233, 808-819, 1349-1373), VLA struct (1353-1382, 1398), TCC_TARGET_NATIVE_STRUCT_COPY (1385-1394), LLOCAL reload (1643-1673), and the planners in struct_copy.c (1277-1327 only as callers).
- The volatile `*p = *p` elision at 828-837 looks wrong for MMIO; only an IR check could show it.
- Lines no program ran: 214-240 (bounds checking), 314-316, 370/395/412 (x87 long double), 573-589 (the direct store of a complex value held in a vreg), 815-817, 842-844, 864-866, 903, 907, 943, 983, 1254-1270, 1351, 1360-1377 (VLA struct), 1399, 1437, 1465-1469, 1496, 1524, 1532, 1571-1572, 1591, 1620, 1636, 1645-1671, 1697, 1746, 1827. No verdict lists the lines of the o0 programs, so a few of these may have run there.
- Condition 8 and 9 rest on reading: cloop.c, cinit.c and pw.c are missed.
