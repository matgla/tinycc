# source/frontend/gen/init/initializer.c

## `init_putv`

- hash: ae12c9b407
- status: draft
- report: static-init-anon-symbol-address-vs-contents-confused.md, static-init-compound-literal-into-bitfield-copies-whole-bytes.md, static-init-complex-long-long-writes-frame-offset.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.** Stores the value on vtop, converted to `type`, at offset `c`: into section data (static), into the constant-template buffer (probe), or by a vstore to the local slot; pops the value.

**Needs.**
1. The value is converted to the element type before its bits are written (all three paths).
2. A relocated value is written only where a relocation can express it.
3. An anonymous-symbol value is copied from its section only when it means the object's contents (an lvalue compound literal), not its address.
4. A compound literal that means its value is copied from its contents, whatever its type (pointer included).
5. A bit-field destination changes only its own bits.
6. A copy from a literal carries every relocation inside the copied range.
7. A complex constant has both parts written.
8. Writes stay inside the destination object.
9. The const_init buffer and the probe buffer hold the bytes the run-time store would produce, or are invalidated.
10. A big-endian storage order destination gets reversed bytes, also when copied from a literal.

**Checked by.**
1. 1112, 1070, 1387. 1387 skips VT_COMPLEX elements; the memmove at 1171 does no conversion.
2. 1099-1130. The anonymous-symbol exemption at 1129 also lets narrow destinations through.
3. NOTHING. 1151/1162 test only that the value's type is not a pointer; VT_LVAL is not tested. WRONG CODE (a.c, h.c).
4. NOTHING. 1162 excludes pointer-typed lvalue literals (the comment at 1152-1161 says "rejects"; they are accepted and wrong). WRONG CODE (h.c).
5. 1200-1222 for plain constants; NOTHING on the memmove path (1171). WRONG CODE (c.c, l.c).
6. 1178-1186, relies on relocations being in offset order.
7. 1230-1238; NOTHING that vtop->c holds a 16-byte value. WRONG CODE for `_Complex long long` (j.c).
8. 1052 (init_assert).
9. 1068-1103, 1379-1415.
10. 1356-1361 and 1208/1223 for scalars and bit-fields; NOTHING on the memmove path.

**Tried.** All wrong results below are the same at -O0, so the judge says "o0", not "hit". Reports written by the verifier: a.c, h.c -> static-init-anon-symbol-address-vs-contents-confused.md; c.c, l.c -> static-init-compound-literal-into-bitfield-copies-whole-bytes.md; j.c -> static-init-complex-long-long-writes-frame-offset.md.
- 3: `static uintptr_t s = (uintptr_t)"hello";` stores the string's bytes, not its address (out/a.c, o0).
- 3, 4: `(char *){"abc"}`, `(int *){&x}`, `(uintptr_t)&(int){5}` in static initializers all print wrong values (out/h.c, o0).
- 5: `struct {unsigned a:3,b:5,c:8;} s = {(int){2},(int){3},(int){4}};` gives 4 0 0, host 2 3 4 (out/c.c, o0); a neighbouring `char` is overwritten (out/l.c, o0).
- 7: `static _Complex long long zl = 5;` real part is -16, host 5; imaginary 0 (out/j.c, o0). The .data bytes are the same -16 for any initial value (verifier), which points at a frame temporary's offset copied from vtop->c at line 1238.
- 6: nested and out-of-order literals with pointers: same (out/g.c).
- 9: probe with conversions, ranges and union/struct overrides: no difference (out/n.c, judged "missed": 50 of 209 lines). Local complex, bool, float and union elements: "missed" (out/e.c, i.c, k.c, m.c), so they prove nothing.
- 10: not run; clang ignores scalar_storage_order, so the judge cannot compare.
- 1, 2: `_Bool` or differently typed literals in static initializers are rejected by gcc (out/b.c, d.c, f.c): invalid, not judged.

**Open.**
- Weak on the local path (1368-1439) and on 1117-1148 (slices), label differences, rodata_rel, long double: hardly or never run.
- Condition 9 with VT_COMPLEX: 1388 writes an unconverted constant's raw bits into const_init_data; no program showed a reader of it.
- The overlap test at 1379 invalidates only for bit-field and struct; a scalar partly outside the buffer is not recorded or invalidated.

## `decl_designator`

- hash: 3f20fb1d14
- status: draft
- report: designator-index-then-field-override-deletes-neighbour-relocs.md, bitfield-override-deletes-packed-neighbour-reloc.md, static-init-override-keeps-earlier-bytes.md, positional-after-nested-designator-skips-subobject.md, range-designator-followed-by-designator-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses one designator or positional step, initializes that subobject at its offset (copying it over a GNU
range) and returns the new high-water extent `al` of the enclosing object.

**Needs.**
1. An array index or range lies inside the array and is not empty.
2. A positional element or member does not run past the end; anonymous integer bit-fields are skipped.
3. The offset is that of the designated subobject.
4. Relocations are deleted over exactly the bytes being re-initialized (bit-fields included).
5. Every overridden relocation is deleted, including in a flexible array member.
6. Bytes of an overridden object do not survive.
7. A range evaluates its initializer once and gives every element the same value and relocations.
8. `al` is the true extent initialized.
9. The following positional initializer continues after the whole designator path.
10. A range followed by further designators (`[0 ... 3].b`) works or is diagnosed.

**Checked by.**
1. 855
2. 901, 914-917
3. 861, 876, 907, 921
4. NOTHING (933-935 uses a stale `elem_size` after `[i].member`, and the declared type's size for a bit-field)
5. 933-935, relying on the size pass having set the flexible array's count (NOTHING in this function says so)
6. report static-init-override-keeps-earlier-bytes.md
7. 950, 958-992
8. NOTHING (995 adds the stale `elem_size` to a member's offset)
9. report positional-after-nested-designator-skips-subobject.md
10. 839 stops the loop; tcc rejects the valid program ("expression expected"): report range-designator-followed-by-designator-rejected.md

**Tried.**
- 4: out/a.c o0, out/b.c o0 (both new bugs); out/a_ctl.c, out/b_ctl.c same; out/i.c same.
- 5: out/f.c (whole flexible member overridden) same; out/c.c unclean (gcc and clang disagree).
- 5: out/e.c rejected by clang (designator into flexible array member subobject).
- 7: out/d.c same (static and local ranges of structs, strings, const, double); out/h.c same (override of ranges,
  big-endian, _Bool, complex, volatile long long).
- 8: no program made the overestimate visible apart from the relocation case; not attacked separately.
- 10: out/g.c, `struct P p[4] = { [0 ... 3].b = v };` stops tcc -O0 with an error (valid GNU C, gcc and clang accept it): range-designator-followed-by-designator-rejected.md.

**Open.**  -Woverride-init paths (819, 903-904, 918-919, 944, 955) were not run. The obsolete `field:` form (830-836)
was not run. The rejection in 10 is reported (range-designator-followed-by-designator-rejected.md).

## `init_putz`

- hash: d6cb144861
- status: draft
- report: yasc-packed-local-zeroing-taken-as-null-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Emits code that zeroes bytes [c, c+size) of an automatic object (word stores, byte stores or a memset call); does nothing for section data.

**Needs.**
1. The written range lies inside the object.
2. Section data in the range is still zero.
3. Nothing is emitted in code that is not wanted, and labelled dead code still gets the zeroing.
4. Word stores are safe when c is not 4-aligned (`underaligned` stays 0): no later LDRD/STRD/STM on that address.
5. Byte stores cover exactly `size` bytes.
6. The memset arguments are in the target's order and the call keeps live values and an enclosing call's arguments.
7. The IR sees these stores or the call as writes of the local (no stale forwarding or dead-store removal).
8. A volatile object's zeroing keeps volatile access (`volatile_access` stays 0).
9. yasc `-Wlifetime`: the zeroing is never taken as a null stored into a non-`?` member.
10. `tcc_state->ir` is non-null whenever a branch emits.

**Checked by.**
1. initializer.c:352 (init_assert; only the upper bound, and not under nocode_wanted)
2. NOTHING here (known: static-init-override-keeps-earlier-bytes.md)
3. put.c: tcc_ir_put (`nocode_wanted & ~0x20000000`)
4. NOTHING (357 tests the size only, not c)
5. initializer.c:410
6. initializer.c:436-455
7. NOTHING in this function (relies on the passes reading VT_LOCAL stores and the escaping address)
8. NOTHING
9. initializer.c:385-386 for word stores only; NOTHING for byte stores (388-419): wrong (report)
10. NOTHING at 421-463 (432 tests `ir`, then 447 and 459 use it regardless)

**Tried.**
- 4: char arrays at odd offsets after a string initializer, far frames (1500, 5000), frame pointer, packed structs: unaligned `str.w` only, no STRD seen on an odd address; judge same.
- 7: loops re-zeroing, partial overwrite, variable index, compound literals among call arguments: same.
- 8: volatile int array in a loop: same (a lost volatile access would not show in output).
- 9: packed `{int *p; char n;}` with `.p = &g` (out/y2.c, out/y2l.c): direct `armv8m-tcc -O0` says "a null pointer is stored in 's.p'". The 8-byte control (out/y4.c) compiles; its judge verdict `o0` is the program's own error (it prints the array `s.n` with `%d`, an address), not a bug. The judge gives "error" for y2l.c and out/y2n.c (report yasc-packed-local-zeroing-taken-as-null-store.md) and "same" for y2.c (no -Wlifetime pragma).
- 10: compound literals in prototype array bounds (out/c.c): compiles and runs.
- 3: goto into `if (0)`, declaration in a switch before a case: same.

**Open.**
- Condition 9 is a false rejection of a valid program on the byte path: reported (yasc-packed-local-zeroing-taken-as-null-store.md).
- Why the judge accepts out/y2.c while direct tcc rejects it was not examined.
- Seen outside this function: `int z = {};` stops with "expression expected before '}'".
- The `!TCC_ARM_EABI` argument order was not run.

## `init_self_push`

- hash: ccaa1cfa08
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Saves the current own-initializer state on a 16-deep static stack and starts a new range [addr, addr+size) (empty beyond depth 16).

**Needs.**
1. depth is balanced with init_self_pop
2. beyond depth 16 the range is empty so nothing is reported

**Checked by.**
1. alloc.c:1318-1322 pairs push/pop around decl_initializer
2. line 181 sets size=0; pop line 189 mirrors the bound

**Tried.**  Nesting depth over 16 (statement expressions in initializers) not run; the effect is only a missing warning.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `init_self_pop`

- hash: c979ef8171
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Restores the state saved by the matching push, or switches the check off when that push overflowed.

**Needs.**
1. called once per push, same depth

**Checked by.**
1. alloc.c:1322 (no early exit between them, tcc_error longjmps out anyway)

**Tried.**  Overflow path (198) not run.

**Open.**  nothing

## `init_self_read`

- hash: c33e771795
- status: draft
- report: init-self-read-after-own-assignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reports the read once per declaration (-Wlifetime in yasc, else -Wuninitialized) and turns the check off.

**Needs.**
1. the read really happens before any write to the variable
2. reported once

**Checked by.**
1. NOTHING for 1 (callers only test that an operand is the variable)
2. line 209 for 2

**Tried.**  `int x = (x = v, x + 1);` warns falsely: new bug init-self-read-after-own-assignment.md (judge: o0).

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `init_self_in`

- hash: b804a40903
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether an lvalue operand is the variable being initialized (by vreg if it is a register candidate, else by frame offset in the range).

**Needs.**
1. a register candidate is identified by its vreg alone
2. another variable's slot is outside [lo,hi)
3. c.i of a VT_LOCAL operand is the frame offset

**Checked by.**
1. lines 222-223
2. line 225-226 and the range test 228
3. NOTHING beyond the VT_LOCAL test in init_self_lvalue/init_self_addr

**Tried.**  Shadowing in a statement expression (inner declaration with own push) ran fine in a2.c.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `init_self_lvalue`

- hash: 3e2b9f2003
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when sv is a non-array local lvalue inside the variable while the check is on and code is generated.

**Needs.**
1. check on
2. code wanted
3. operand is a local lvalue, not an array/VLA
4. operand is in the variable

**Checked by.**
1. line 233-234 all four terms

**Tried.**  none beyond the reads in a1/a2.

**Open.**  nothing

## `init_self_is_ptr`

- hash: 158eccadc3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a register-held operand's vreg was recorded as holding an address inside the variable.

**Needs.**
1. the vreg was recorded in this element and is still the address (not redefined)
2. list not overflowed (8)

**Checked by.**
1. NOTHING for 1 (a vreg reassigned to another address stays in the list)
2. line 280 only bounds it, silently dropping the 9th

**Tried.**  Reassigned pointer `a = &x; a = &y; *a` attempt (a2.c g): x is then a non-register and no warning came; false-positive not shown. Overflow at 9 not tried.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `init_self_addr`

- hash: ad139c4e6a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when sv is an address of the variable (non-lvalue VT_LOCAL inside it) or a recorded address vreg.

**Needs.**
1. operand is not an lvalue
2. VT_LOCAL operand lies in the variable
3. vreg is a recorded address

**Checked by.**
1. lines 256-260

**Tried.**  none

**Open.**  nothing

## `init_self_ir`

- hash: 6c9e91dcc7
- status: draft
- report: init-self-read-after-own-assignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Called for each IR instruction emitted during the initializer: reports a read of the variable (directly or through a recorded address) and records the vregs that receive its address.

**Needs.**
1. no code generation in a discarded context (line 268)
2. a write to the variable is not treated as a read, and clears the not-yet-set state
3. address copies via LEA/ASSIGN/ADD/SUB are all followed
4. no address is lost after 8 vregs

**Checked by.**
1. line 268
2. NOTHING (write to the variable is not looked at: bug init-self-read-after-own-assignment.md)
3. line 277-278 (other ops, e.g. cast, MUL, or a call result, are not followed)
4. line 280 drops silently

**Tried.**  Judged a1.c (o0 hit for the missing write condition); a2.c ran lines 270-278 without a mismatch.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `init_self_value`

- hash: dceb720139
- status: draft
- report: init-self-read-after-own-assignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  After the expression, reports a read when the value left in vtop is the variable itself (or loaded through a recorded address).

**Needs.**
1. same as init_self_ir for the final vtop

**Checked by.**
1. lines 288 (same tests; same missing write condition)

**Tried.**  none

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `parse_init_elem`

- hash: f8149d59f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses one initializer element (constant or any expression) with the own-initializer check armed for it.

**Needs.**
1. check armed only for a local with non-empty range
2. pointer list cleared per element
3. check off again after the element, nested initializers re-arm through pop
4. EXPR_CONST result is constant or an anonymous symbol

**Checked by.**
1. line 298-299
2. line 299
3. line 336 and init_self_pop restoring `on`
4. lines 310-316

**Tried.**  Nested declarations in a statement expression ran in a2.c: state restored correctly.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `init_assert`

- hash: 6a321a9566
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Internal-error assertion that the write offset does not pass the section or the local area.

**Needs.**
1. offset <= data_offset / local_offset when code is wanted

**Checked by.**
1. line 342

**Tried.**  none (assertion only)

**Open.**  nothing

## `decl_design_delrels`

- hash: 58d8ae5aa3
- status: draft
- report: bitfield-override-deletes-packed-neighbour-reloc.md, designator-index-then-field-override-deletes-neighbour-relocs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Deletes relocations of sec whose offset lies in [c, c+size) by compacting the relocation table.

**Needs.**
1. the range is exactly the overridden bytes
2. c+size does not overflow int
3. data_offset reduced once per deleted entry

**Checked by.**
1. callers give elem_size*nb_elems (initializer.c:935); range is too wide for bit-fields and `[i].member` per open reports
2. line 497 and the copy at 501-503 keep order

**Tried.**  Known bugs only (see report line); not attacked. out/a3.c (verification, 2026-12-09): overriding `[0]`/`.p` pointer initializers of static and local arrays/structs ran all 12 lines, same.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `decl_design_flex`

- hash: 0a7f93834d
- status: draft
- report: empty-brace-unsized-array-has-one-element.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Grows a flexible array's element count for an index, or errors when it cannot (bounded by a union, nested, zero-size).

**Needs.**
1. index stays below the union bound
2. only the flex array ref grows
3. a nested flex array is rejected

**Checked by.**
1. lines 513-514
2. line 511
3. lines 518-522

**Tried.**  Ran in a2.c (struct, no flex path of note); not attacked.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `ovr_get`

- hash: 65c0df5c8e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the init_params's InitOvr record, allocating a zeroed one (hw very low) and linking it on init_ovr_top.

**Needs.**
1. record is unique per params
2. linked once so unwinding can free it

**Checked by.**
1. line 563

**Tried.**  Not run in a2.c. out/a4.c (verification, 2026-12-09, `// diag: -Woverride-init`, one expected override warning) ran all 7 lines, same.

**Open.**  Order-sensitive aggregate cases and the 8-address overflow were not run.

## `ovr_release`

- hash: 1f65415622
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees an InitOvr record and its three arrays.

**Needs.**
1. record is already unlinked
2. the arrays belong to it alone

**Checked by.**
1. callers init_ovr_free (lines 594-603) and the unwind (586-588)

**Tried.**  out/a4.c (verification, 2026-12-09) ran all 6 lines via init_ovr_free, same.

**Open.**  nothing

## `init_ovr_unwind`

- hash: 37afb8593c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops and releases every InitOvr above `to` on the global list after a longjmp.

**Needs.**  1. `to` is on the list or NULL.
2. no live init_params still points at a released InitOvr.

**Checked by.**  1. recover.c: r->ovr_top is saved at the recovery point and the list is LIFO.
2. NOTHING here: the unwound initializers' frames are gone with the longjmp.

**Tried.**  (Sonnet) no program reached the function; error inside an initializer was not attacked. Verification (Opus): q1.c (diag program: an undeclared name inside a local initializer, recovered) ran 6 of 6 lines; the expected error matched at every level (same).

**Open.**  An error inside an initializer with -Woverride-init warnings pending is untested.

## `init_ovr_free`

- hash: bf96ccdabe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unlinks p->ovr from the global list, releases it and clears p->ovr.

**Needs.**  1. p->ovr is NULL or on the list.
2. nobody reads p->ovr afterwards.

**Checked by.**  1. ovr_get links every InitOvr (567-568); 597-602 finds it.
2. line 604 clears the pointer.

**Tried.**  Ran all 9 lines in every program (ASan clean).

**Open.**  nothing

## `init_ovr_quiet`

- hash: 3fba5a02db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the InitOvr as warned so ovr_before gives no more warnings.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  Verification (Opus): q1.c (`int a[100] = {[3] = 1, [3] = k, ...}` under -Woverride-init: probe, then the per-element pass) ran 3 of 3 lines; exactly the one expected warning (same).

**Open.**  nothing

## `ovr_push`

- hash: b1b8c3907f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds [lo,hi) to the set, extending the last range if it touches lo, and raises the high-water mark.

**Needs.**  1. the new range overlaps no earlier range except possibly the last.
2. capacity grows before the write.

**Checked by.**  1. callers cut [lo,hi) first (ovr_before; the split in ovr_cut; ovr_after after ovr_before's cut).
2. lines 622-626.

**Tried.**  r1-r4, u1, u2, b1, l1: ranges, unions, bit-fields, range designators; warnings matched.

**Open.**  nothing

## `ovr_cut`

- hash: d27b3fa0be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes [lo,hi) from the set (split, trim, delete), drops union records at offsets inside it, returns whether any bit was present.

**Needs.**  1. a split appends and the loop still scans the appended tail.
2. a delete swaps in the last range and rescans index i.
3. lo >= hw means nothing is present.
4. union records are dropped only on a hit and only those whose offset is in the cut.

**Checked by.**  1. lines 647-651.
2. line 660 (i--).
3. line 639; hw raised at 631-632 for every push.
4. lines 664-667; a partial cut of a union that keeps its record cannot arise: a union's bytes are reached only through its own type.

**Tried.**  u1, u2, l1, e2: split, trim, delete branches and union drops; no false or missing warning.

**Open.**  nothing found

## `ovr_union_member`

- hash: 879a514482
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the member given to the union at byte C; returns nonzero if another member of the same union was given before, and cuts the union's bits.

**Needs.**  1. (off, u) names one union instance.
2. the cut covers the union's whole size.
3. record array capacity.

**Checked by.**  1. off = c*8 with c the pre-cumofs offset passed by ovr_find_field.
2. line 685.
3. lines 689-693.

**Tried.**  u1, u2, l1: switch, same member twice, union arrays, designator chains: as expected.

**Open.**  A union reached through an anonymous member (cumofs != 0) is not tracked here; ovr_cut still catches overlaps and no missing warning was found.

## `ovr_range`

- hash: dc3fcc9970
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bit range [lo,hi) of an element at c, or the bits of a bit-field.

**Needs.**  1. bit-field BIT_POS is relative to byte c.
2. size is one element's size.

**Checked by.**  1. b1.c bit-field cases matched.
2. r1-r4: range designators gave the right warnings.

**Tried.**  b1.c, r1-r4.

**Open.**  nothing

## `ovr_field`

- hash: a5e41b3422
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the step to field f (union state, leaf, leaf_is_field) for the next ovr_before.

**Needs.**  1. in_union only for a direct member of the union.
2. OVR_SWITCHED holds for the rest of the designator chain.

**Checked by.**  1. ovr_find_field line 734 passes NULL type when cumofs != 0.
2. line 723 and the reset at line 819.

**Tried.**  u1, u2, l1: .u.a/.u.b chains and array elements.

**Open.**  nothing

## `ovr_find_field`

- hash: 79e6d0d2fb
- status: draft
- report: anon-union-designator-store-not-marked-union.md, ovr-find-field-anonymous-member-override-init.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Looks up designated field `v` in struct/union `type`, outputs its byte offset in `*cumofs`, and records the field step in `p->ovr` for `-Woverride-init` union-member tracking.

**Needs.**
1. `find_field` reports whether the path from `type` crossed an anonymous union (`via_anon_union`) so the caller can mark the designated-initializer store `union_member`.
2. `ovr_field` receives the enclosing union `Sym` (at that union's byte offset) whenever the designator steps into or through a union, even when `*cumofs != 0` via an anonymous struct inside a union or an anonymous union inside a struct.
3. `ovr_field` does not treat two offset-0 fields of the same anonymous struct inside a union (`*cumofs == 0`) as different union members switching.
4. When `p->ovr` is NULL, `ovr_field` is not called.

**Checked by.**
1. NOTHING: `initializer.c:732` passes `NULL` as `via_anon_union` to `find_field` (`anon-union-designator-store-not-marked-union.md`).
2. NOTHING: `initializer.c:734` passes `*cumofs ? NULL : type` to `ovr_field`, dropping the union whenever `*cumofs != 0` or `type` is an outer struct wrapping an anonymous union (`ovr-find-field-anonymous-member-override-init.md`).
3. NOTHING: `initializer.c:734` passes `type` (the union) and `f` (the inner struct's field) whenever `*cumofs == 0` (`ovr-find-field-anonymous-member-override-init.md`).
4. `initializer.c:733` (`if (p->ovr)`).

**Tried.**
- 4 and baseline behavior: `out/ovr_cov.c` (5 of 5 lines ran, `same`). All `NOTHING` conditions match the filed reports (`out/ovr_anon_union.c` and `out/ovr_edge.c`).

**Open.** Nothing.

## `ovr_index`

- hash: 230fefba58
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the step to array element index unless already SWITCHED.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `ovr_design_flex`

- hash: ab7cd0dada
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  decl_design_flex, then records the index step.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `ovr_before`

- hash: 9c4e49a62b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Cuts the bits an element is about to take, warns if something earlier was there or a union switched, pushes a frame for ovr_after.

**Needs.**  1. the warning text matches leaf/f.
2. size is right for field leaves and element leaves.
3. the stack grows before the write.
4. no warning when warned.

**Checked by.**  1. lines 769-775.
2. lines 764-765.
3. lines 777-781.
4. line 767.

**Tried.**  u1, u2, l1, b1, r1-r4, e1, e2: warnings matched at every level. e2 gave o0 only because my expect comment allowed one warning on a line holding two. Verification (Opus): e2.c `o0` confirmed as the program's own expect comments (tcc rightly gives two warnings, for .x and [3], on each of lines 4 and 6; one expect per line): not a bug.

**Open.**  nothing

## `ovr_after`

- hash: 112940519c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops the frame and records the whole element range in place of its sub-ranges.

**Needs.**  1. frames balance with ovr_before.
2. the pushed range is disjoint from the rest.

**Checked by.**  1. line 793.
2. ovr_before already cut [lo,hi).

**Tried.**  r1-r4, u1, u2, b1: no missed or extra warning.

**Open.**  nothing

## `label_diff_record`

- hash: c754ad9a1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Queues a fixup for the label difference just stored at sec+c and clears the pending labels.

**Needs.**  1. pending labels belong to the value just stored.
2. size matches the stored width.

**Checked by.**  1. NOTHING here; callers (1249-1260) call it only when is_label_diff.
2. callers pass the case width.

**Tried.**  (Sonnet) no program reached it. Verification (Opus): q2.c (static int table of `&&l - &&l0`, dispatched by `goto *`) ran 12 of 12 lines, judged same. A `long long` table is rejected ("not computable at load time") on this 32-bit target, as the 8-byte case exists only under PTR_SIZE == 8: not a miscompile.

**Open.**  Not attacked; the known label-diff report concerns const reads, not this function.

## `sso_reverse_bytes`

- hash: 85266ac7cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reverses n bytes in place.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `skip_or_save_block`

- hash: 1daea21db4
- status: draft
- report: pack-state-leak-through-pragma-restart.md, tccpp-pack-capture-leaks-after-pop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Skips (str NULL) or records into a new token string (str set) the tokens of one braced block or of one expression up to a top-level `,` `;` `}` `)` `]`, with the pack and FP_CONTRACT state and @assert operands carried, and leaves the terminator as `tok`.

**Needs.**
1. Terminator at nesting level 0 ends a non-braced expression; nested `{ ( [` are balanced.
2. A braced block ends exactly at its matching `}`; stray `)`/`]` do not end it.
3. Every token read up to the end is recorded once, and the lookahead token after it is not.
4. `#pragma pack` read in the lookahead after the end is applied once, in file order, and not saved.
5. `#pragma pack` inside the block travels with the tokens (replay), is not applied now.
6. FP_CONTRACT state at save time goes with the tokens.
7. EOF inside a block: error or longjmp, no leak, `pp_pragma_capture` restored on every exit.
8. System-macro ranges stay in step with recorded tokens.
9. @assert operand is saved with NDEBUG as it is here; `level` is correct after it.
10. Unused capacity trimmed without losing the EOF token.

**Checked by.**
1. line 59, 108-112
2. line 108, 112-116
3. line 101-104, 140-145
4. line 140-145 (the open pack reports say the capture-vs-apply decision is made in tccpp.c next(), NOT here)
5. line 44 (pp_pragma_capture), decision in tccpp.c next()
6. line 45-52
7. line 73-95 (pp_pragma_capture restored at 79, 84; not at 61-71 break, which falls to 131)
8. line 99-100
9. line 120-128 (relies on yasc_assert_save leaving tok at its ')')
10. line 146-154

**Tried.**
1-3. out/a1.c, a3.c, a4.c, c1.c: nested braces, designators, '}' and ')' in char constants, comma expressions in typeof, VLA bounds, brace in macro body, unsized arrays: same.
4-5. out/a2.c, b3.c: pack push/pop inside, around and after function bodies: same (the open pack reports not re-run).
6. out/b2.c: FP_CONTRACT ON/OFF around static initializer and function: same, lines 50-51 ran. b1.c (fma result) was unclean: the hosts disagree.

**Open.**  Lines 66-71 (`;` stop in static initializer with missing `}`), 75-91 (EOF paths), 122-127 (@assert in yasc) never ran: error paths and yasc not tried. Condition 8 (system-header macro ranges) and 9 not exercised. Weak: only valid, ordinary programs; the function hardly runs its error paths.
