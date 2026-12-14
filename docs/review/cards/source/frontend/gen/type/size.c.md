# source/frontend/gen/type/size.c

## `compute_aapcs_natural_alignment`

- hash: 609a9aa578
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the AAPCS doubleword-test alignment of a type: scalar alignment, or for a struct/union the max member alignment (packed forces 1, member `aligned` raises it).

**Needs.**  1. Matches the caller-side copy compute_aapcs_member_alignment (tccir_operand.c), so va_arg and the call agree.
2. Nested structs count by their members, not their own aligned attribute.
3. Spilled member lists are walked via sym_first.

**Checked by.**  1. Textually mirrored (lines 59-67 vs tccir_operand.c); a1.c ran 21 of 24 lines, caller and va_arg agreed.
2. Line 49-50 recursion. (Arrays of aligned structs go through type_size and do count the struct's aligned attr: inconsistent with 2, but both copies do it.)
3. Line 46 sym_first.

**Tried.**  a1.c: va_arg after int for arrays of aligned struct, nested aligned struct, packed arrays, union member, bitfields: same.

**Open.**  Whether gcc agrees on array-of-aligned-struct members is not checkable (hosts are x86); lines 44, 60, 67 not reached.

## `vla_elem_align`

- hash: 0dc060328f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the alignment of the innermost element type of a VLA type (`int[n][m]` aligns as int).

**Needs.**
1. Every VLA level is stripped (`type->ref->type` of a VLA is its element type).
2. The innermost type has a known alignment (type_size sets `a`).

**Checked by.**
1. size.c:191-192 (the while loop on VT_VLA).
2. type_size; the element type of a VLA is complete (declarator rejects incomplete element types).

**Tried.**  nothing needed (no NOTHING). out/p2.c (`int[n]`, `double[n][m]`, `short (*)[m]`, `long long (*)[n][3]`,
`char[n+1][n]`) runs all 5 lines: `same`.

**Open.**  nothing

## `vpush_vla_struct_offset`

- hash: 6a6d3d7d9c
- status: draft
- report: vla-struct-bitfields-each-add-a-unit-at-runtime.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Pushes the runtime byte offset of field TARGET of a struct with VLA members (TARGET NULL: the struct's
size), walking the fields in order, aligning each and adding its size.

**Needs.**
1. Each field's alignment is that of struct_layout (VLA: element alignment; `aligned` attribute honoured).
2. Each field adds the bytes struct_layout gives it; bit-fields that share a storage unit add it once.
3. A VLA field adds its runtime size (its size slot `f->type.ref->c`).
4. The total is rounded up to the struct's alignment (`ref->r`).
5. The offsets agree with the static `f->c` that member access uses for the fields struct_layout placed statically.

**Checked by.**
1. size.c:208-230.
2. NOTHING: size.c:214-218 adds `type_size` of every field, bit-fields included.
3. size.c:235-236.
4. size.c:241-247 (with `ref->r`; see docs/bugs/vla-struct-member-aligned-attribute-ignored-by-layout.md for an
   `aligned` VLA member, where `ref->r` is too small).
5. NOTHING (follows from 1 and 2).

**Tried.**  2/5: out/vbf1.c and out/p3.c line 1 (bit-fields before a VLA member): judge `o0`, every level ->
vla-struct-bitfields-each-add-a-unit-at-runtime.md. out/p3.c lines 2-5 (int, double, short[n][m] VLA members, an
`aligned(8)` char after a VLA) match gcc.

**Open.**  Packed structs (`__attribute__((packed))`) with a VLA member were not tried.

## `vpush_type_size`

- hash: 0326512952
- status: draft
- report: vla-union-sizeof-adds-vla-members-to-fixed-size.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Pushes the size of TYPE as known at run time (a VLA's size slot, a struct/union with VLA members computed,
otherwise the constant) and stores its alignment in `*a`.

**Needs.**
1. VLA: the size slot and the element alignment.
2. Struct with VLA members: the runtime layout (vpush_vla_struct_offset).
3. Union with VLA members: the largest member, the VLA ones by runtime size, rounded to the union's alignment.
4. Other types: a complete type (error otherwise).

**Checked by.**
1. size.c:254-258.
2. size.c:277-278.
3. NOTHING: size.c:265-276 adds every VLA member's size to `ref->c` (which already counts the VLA slot); no max, no
   rounding.
4. size.c:282-284.

**Tried.**  3: out/vun1.c, judge `o0`, every level -> vla-union-sizeof-adds-vla-members-to-fixed-size.md. 1: out/p2.c
`same`. out/p1.c (Sonnet's) is `rejected` (clang refuses VLA members and it states no output); p3.c/vbf1.c cover it.

**Open.**  Line 284 (unknown type size error) not run.

## `pointed_type`

- hash: 502d92568b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns &type->ref->type.

**Needs.**  1. type is a pointer/array/VLA with non-NULL ref.

**Checked by.**  Callers (objsize.c, fortify.c) pass pointer types.

**Tried.**  none beyond the types

**Open.**  nothing

## `type_size`

- hash: 39a3fdde84
- status: draft
- report: alignof-typedef-aligned-attribute-ignored.md, packed-enum-attribute-ignored.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the compile-time size of a type and stores its alignment in *a; -1 for an incomplete enum, a negative size for an unsized/VLA array.

**Needs.**
1. A complex type gets 2x the base size and the base alignment, for every base (float, double, long double, integer).
2. A struct that is incomplete but completed elsewhere is resolved before s->c / s->r are read.
3. An array's size is element size times count, and its alignment includes any alignment attribute on the array type.
4. The element-size sign trick (ts < 0 && s->c < 0) cannot turn a valid size into a wrong one.
5. The product ts * s->c does not overflow tcc_size_t.
6. An enum's size follows its attributes (packed) and its range.
7. Each scalar kind (char/short/int/llong/float/double/ldouble/half/bf16/q-types/bool/void/function) gets size and alignment of the target ABI.
8. *a is always written when a size is returned.

**Checked by.**
1. 84-111 (a1.c same)
2. 117-118 (a1/a3 only partly ran: 118 never ran, no module in these programs)
3. NOTHING for the alignment attribute: line 129 takes the element's alignment, and a CType does not carry a typedef's `aligned`; the attribute is lost in the `_Alignof(type-name)` path (unary.c:314-318, primary.c:538-544), not in this function (verifier)
4. NOTHING
5. NOTHING
6. NOTHING (line 140 only handles incomplete enums; size comes from VT_INT at 159)
7. 145-179
8. every branch writes *a

**Tried.**
- 3: out/b2.c, out/b3.c: `_Alignof` of `int[3]` typedef aligned(16) gives 4, hosts 16 (new bug: aligned-array-typedef-alignof-ignores-attribute.md; also a scalar typedef, so the cause is in the alignof caller, not here).
- 4: arrays of an incomplete struct completed later (out/a3.c): sizeof matches hosts.
- 5: not tried (a valid program cannot have an array that large on a 32-bit target).
- 6: out/b1.c, out/a3.c: packed enum is 4 bytes, hosts 1 (known report packed-enum-attribute-ignored.md).
- 1, 7: out/a1.c complex of char/short/int/long long/float/double/long double in structs: sizes and offsets match.

**Open.**  Weak: a1.c ran 41 of 49 lines; line 118 (yasc_tag_complete), 131 (ts<0 && s->c<0), 142-143 (incomplete enum), 147-148 (long double), 171-172 (q-types) never ran. Half/bf16/_BitInt, VLA typedef and module (yasc) tag completion not tried. Used 6 of 40 programs.
