# source/frontend/gen/store/struct_copy.c

## `ir_emit_small_aggregate_chunks`

- hash: 5e68d43715
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits an aggregate copy of at most 16 bytes as chunk LOADs into temps followed by chunk STOREs, skipping chunks
with no covered byte and, if `narrow_padding` and not volatile, narrowing a chunk to its last covered byte.

**Needs.**
1. An overlapping source and destination copy as if through a temporary.
2. `tmp_vr` and `covered` are indexed in bounds.
3. Every value byte of every member is marked in `covered`, bitfields included.
4. No access passes the object's end.
5. A volatile object is accessed with uniform width, inside the object.
6. A misaligned chunk is marked so that codegen uses no LDM/LDRD on it.
7. A register-deref side's address is its vreg alone (its `c.i` carries nothing).
8. A register-deref destination's address vreg is not changed by the earlier stores of this same copy.
9. A later wider read of the copied bytes is not partly forwarded from these chunks.

**Checked by.**
1. struct_copy.c:435-451 before 452-466 (all loads, then all stores).
2. struct_copy.c: small_aggregate_copy_plan / small_unaligned_copy_plan (size <= 16, 16-byte memset).
3. NOTHING for bitfields: small_copy_cover takes `f->c & ~(bw - 1)` as the unit offset, which assumes `f->c` is a
   multiple of the access width. Other members: small_copy_cover marks every byte.
4. small_aggregate_copy_plan `size % w`; small_unaligned_copy_plan `(size & 3) == 3`; padded path `size & 3`.
5. struct_copy.c:441, 457; vstore.c:1312-1313 keeps volatile off the unaligned plan, whose full-width tail would
   overrun; struct_copy.c:484 for the padded path.
6. struct_copy.c:386 (small_copy_lval), plus the sticky `side->underaligned`.
7. NOTHING seen (the comment at struct_copy.c:375-377 is a claim; vstore.c: IS_REG_DEREF_LVAL was not read).
8. NOTHING: the destination ADDs (and offset-0 store) use `dst->vr` after earlier stores.
9. small_copy_cover `n > w` / `bw > w` (a field is never split across chunks).

**Tried.**  All "same"; together the runs executed all 31 lines.
- 3: bf1-bf4 (hand-written packed / pack(2) bitfields), rnd0-rnd2 (40 random packed bitfield structs each).
- 7: packed members and array elements through pointers (pm), `p[i++]`, pointer chains (misc; chain never ran the code).
- 8: a destination pointer stored inside the destination itself, local and global union (selfp).
- Also: self and partial overlap (ov), trailing padding (pad, hole2), padding-only chunks (hole), unaligned fields
  (un), volatile (vol), params, returns, compound literals, statement expressions (misc).

**Open.**  The coverage of 3, 7 and 8 is thin: "same" does not guard them. It was not confirmed that the random structs
ever gave a bitfield an `f->c` that is not a multiple of its width, nor that selfp kept the pointer in a re-read vreg.
Condition 6 was attacked only through programs that run, not by reading the emitted instructions.

## `small_copy_lval`

- hash: 323bf38089
- status: draft
- report: struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Returns the lvalue of type `ct` at byte `off` of one side of an inline aggregate copy, emitting an `ADD` for a register-deref side with `off != 0`.

**Needs.**
1. A frame or global side addresses the same object at `c.i + off` (same `r`, `vr`, `sym`).
2. A register-deref side addresses `value(side->vr) + off`; `side->c.i` is not a displacement.
3. `side->vr` still holds the same address when each chunk is accessed, including after earlier chunk stores.
4. A volatile side stays volatile.
5. The access is marked underaligned whenever its address may not be 4-aligned.
6. The integer chunk type must not claim anything about the stored object's type (alias class).
7. Other sticky lvalue marks that affect meaning survive (`union_member`, `sso_reversed`).

**Checked by.**
1. Lines 408-411.
2. Lines 387-406; `c.i` dropped for a vreg lvalue by `svalue_to_iroperand` (comment in vstore.c, not read).
3. NOTHING.
4. Line 383; vstore.c sets `volatile_access` from the type before the call.
5. Line 386; relies on `side->underaligned` (unary.c member access, op.c `gen_op`).
6. NOTHING (reported).
7. NOTHING: `union_member` is not copied (same report, same fix). `sso_reversed` is not needed for a byte copy.

**Tried.**
- 3: `c2.c` (self copy and neighbouring elements through pointers): same, all 29 lines ran. No program changed the base pointer by the copy itself.
- 5: `a3.c`, `c1.c` (ternary and comma of packed members): missed, those copies take the vstore word path.
- 6: `e1.c`, `b1.c`: hit.
- 6, other emitters: `a1.c`, `a2.c`, `d1.c`: hit (same report; their copies do not reach this function). `b2.c`: unclean (the program's unsequenced printf arguments).

**Open.**
- `-fno-strict-aliasing` runs of `a1`/`a2` through a pragma did not reach this function, so they say nothing.
- Volatile sides and `union_member` on its own were not run.
- Whether a ternary or statement expression loses `underaligned` on the vstore word path is not settled.
- `ir_emit_struct_unit_copy` looks to share the alias-mark fault; not tested.

## `ir_emit_struct_unit_copy`

- hash: 2102b934f4
- status: draft
- report: unit-copy-packed-global-marked-word-aligned.md, struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits a copy of a struct of at most 16 bytes as 1/2/4-byte unsigned/int LOAD+STORE pairs from `src` to `dst`.

**Needs.**
1. `size` is 1..16, so `cut[]` is not overrun.
2. The chunks cover [0,size) exactly once.
3. A chunk is marked word aligned only if its address is.
4. A read of a member wider than one chunk is not forwarded wrongly from the narrower stores.
5. Volatile accesses stay volatile (whole object, or a volatile member).
6. The int/short/char chunk type does not let a pass think a member of another type is not written.
7. `src` and `dst` are local or global lvalues whose `c.i` offset codegen honours.
8. The two sides are the same object or disjoint.
9. Reverse-storage-order members are copied as raw bytes.

**Checked by.**
1. struct_copy.c:169; vstore.c: caller tests `size > 0 && size <= 16`.
2. struct_copy.c:185-209, 245.
3. NOTHING for offsets 0 mod 4 of a packed global (lines 227, 242): bug, report above. Local sides: vstore.c: caller tests `c.i & 3`.
4. NOTHING in this function: line 179 leaves a misaligned 4-byte member to several smaller chunks, and `struct_member_copy_safe` tests width, not offset.
5. Whole object: lines 224, 241. Volatile member of a plain struct: NOTHING.
6. NOTHING (pointer members: the open report).
7. vstore.c: caller (`is_local_copy || is_mixed_copy`).
8. C semantics; vstore.c: caller skips the identical local slot.
9. No swap is emitted (lines 217-243); `sso_reversed` is left 0 by line 218.

**Tried.**
- 3: out/e1.c, out/d2.c hit (STRD). out/a1.c, b1.c, b2.c, c1.c, d1.c same (no pairing formed).
- 4: out/a2.c same (misaligned int and short members, constants and runtime values, local and global source).
- 5: nothing run.
- 6: out/a3.c same (float member, loop reading it through `float *`, forwarding of float values).
- 9: nothing run.
- Union, array and nested struct members: out/a4.c missed (its 3-byte array is rejected by the caller's gate).

**Open.**  LDRD on the load side was not reached: `symaddr_cse` rewrites loads only in its late run, which is not invoked.
Volatile members, scalar_storage_order, unions and nested structs never ran. Lines 170 and 209 did not run.

## `struct_has_vla_member`

- hash: de9231168e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a struct/union type has a top-level VLA member.

**Needs.**  1. only the struct's own members are scanned (nested structs are not).
2. members are walked via sym_first.

**Checked by.**  1. nothing beyond the types; nested-struct VLA is not possible in GNU C (a VLA member lives only in a local struct).
2. line 33 sym_first.

**Tried.**  none (trivial predicate).

**Open.**  nothing

## `struct_has_bitfield_member`

- hash: 043890e1b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if a struct has a top-level bitfield member; only steers a size limit (16 vs 4).

**Needs.**  none beyond the types

**Checked by.**  line 48,50

**Tried.**  none (trivial; a wrong 'no' only picks memmove).

**Open.**  nested struct bitfields are not seen; only affects tuning.

## `struct_is_single_2byte_scalar_member`

- hash: a3da5dd7e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a struct whose only member is a non-bitfield 2-byte scalar at offset 0.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v1.c (verification, Opus): packed one-short struct copied local to local (f2): same, 7 of 9 lines ran.

**Open.**  nothing

## `struct_is_small_bitfield_word`

- hash: 6cbd8fbbf7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a 1/2/4-byte struct made only of bitfields.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v1.c (verification, Opus): packed all-bitfield 2- and 4-byte structs copied local to local and global to local (g2, g4, m4): same, 10 of 12 lines ran.

**Open.**  nothing

## `bitfield_unit_width`

- hash: bd8c00b481
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Width in bytes of the access unit of a bitfield (0 for byte-wise).

**Needs.**  1. mirrors adjust_bf's choice of access type.

**Checked by.**  1. line 103-112 reads auxtype; not compared against adjust_bf here.

**Tried.**  NOTHING for mirror agreement; a1-a5 (bitfields of unsigned, unsigned char, unsigned short, unsigned long long:40, packed, 3-field mixes): a2-a5 judged 'same'; a1 is 'unclean' on re-judging (gcc -O2 prints 11293 where clang prints 29), so it proves nothing (verification, Opus).

**Open.**  if adjust_bf changes its rule this drifts; not found wrong.

## `struct_member_copy_safe`

- hash: 041ee49813
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if a struct has a bitfield and every member is accessed in a 1/2/4-byte unit.

**Needs.**  1. every non-bitfield member is scalar of size 1/2/4 (nested aggregates rejected).
2. at least one bitfield.

**Checked by.**  1. lines 146-148.
2. line 151.

**Tried.**  none (rejecting is always safe; the result only restricts a rewrite).

**Open.**  a 2-byte array member passes as size 2 (member size, not element); that is only a rewrite-size question, not tested.

## `struct_is_single_1byte_scalar_member`

- hash: 3278423d93
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a struct whose only member is a non-bitfield 1-byte scalar at offset 0.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v1.c (verification, Opus): one-char struct copied local to local (h1): same, 6 of 9 lines ran.

**Open.**  nothing

## `small_copy_cover`

- hash: cbb417ee08
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks bytes of t at base as covered, returns 0 if an access is wider than the chunk, unaligned, or out of bounds.

**Needs.**  1. every scalar/bitfield unit is 1/2/4 bytes, <= w, naturally aligned and inside the object.
2. flexible/incomplete/VLA/vector/complex members are rejected.
3. covered[] bytes cover every byte that holds data (so padding-only chunks may be skipped).
4. bitfield unit offset f->c&~(bw-1) matches where adjust_bf really reads.

**Checked by.**  1. line 295 and 310.
2. lines 276, 305.
3. lines 298, 313 (unions: each member marks its own bytes, union of marks).
4. line 292 (mirrors bitfield_unit_width; NOTHING comparing with adjust_bf).

**Tried.**  4: a1-a5 programs: bitfield struct a:3 b:7 c:9 + chars, short b:12 between chars, char bitfields :3/:7/:1, packed bitfield between bytes, unsigned long long x:40, union members of 1/2 bytes, arrays of scalars and of structs inside packed structs; a2-a5 'same' on every level, a1 'unclean' (the hosts disagree) on re-judging (verification, Opus).

**Open.**  a bitfield whose bits cross out of the aligned unit in a packed struct (non-straddle 8-byte path) is only reached through the 40-bit case; wider combinations not exhaustively tried.

## `small_aggregate_copy_plan`

- hash: 80f0c59e39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks chunk width w=min(4,align, offsets' alignment) and counts data-carrying chunks, or 0.

**Needs.**  1. size % w == 0 so chunks stay in the object.
2. w is no wider than any member's access (small_copy_cover).
3. chunk loads are aligned for the side offsets.

**Checked by.**  1. line 332.
2. line 335.
3. lines 330-331 (register-deref sides trusted to type alignment: caller).

**Tried.**  none: a3, a4 (padded aligned structs, struct via pointers) same.

**Open.**  register-deref sides with an under-aligned pointer not tried.

## `small_unaligned_copy_plan`

- hash: 13c4b730e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Plans 4-byte (possibly unaligned) chunks for a packed type, last narrowed to the end.

**Needs.**  1. align<4, size not 4k+3, machine has unaligned words.
2. every field fits in one chunk.
3. no read past the object.

**Checked by.**  1. line 358-359.
2. line 362 (w=4, alignment of fields ignored for natural alignment? cover requires base%n==0 inside the aggregate).
3. line 358 refuses 3-byte tail; chunk narrowing at 415-425.

**Tried.**  none: a2, a5 packed structs of 5-10 bytes, with bitfields, arrays and nested structs, local and via pointers: same.

**Open.**  the open report unit-copy-packed-global-marked-word-aligned is a neighbour (different function); not re-tried.

## `small_copy_chunk_width`

- hash: bcfc6996b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Width (1/2/4) of the load/store for the chunk at p: up to the last covered byte, rounded up to a power of two.

**Needs.**  1. result <= w.
2. 3 covered bytes round to 4, which stays inside the chunk (and the object if size%4==0 or the chunk is not last).

**Checked by.**  1. rounding capped by end-p<=w, w a power of two.
2. callers: plan functions refuse 4k+3 sizes; aligned plan needs size%w==0.

**Tried.**  none: a2-a5 same (a1 is 'unclean', the hosts disagree).

**Open.**  nothing

## `ir_emit_small_aggregate_copy`

- hash: e1c55edd46
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Thin wrapper: emits the chunk copy with narrow_padding 0.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none (trivial wrapper).

**Open.**  nothing

## `ir_emit_small_unaligned_copy`

- hash: f9d269b9e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Thin wrapper: emits the chunk copy with w=4 and narrow_padding 1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none (trivial wrapper).

**Open.**  nothing

## `ir_emit_small_padded_local_copy`

- hash: 857df3b950
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies a LOCAL->LOCAL aggregate whose last 2 bytes are padding, skipping the copy when src and dst are the same slot; returns 1 if handled.

**Needs.**  1. size multiple of 4, align 4, both sides plain non-volatile locals.
2. plan has w==4 and trailing padding uncovered.
3. identical src/dst slot needs no code.
4. a copy between overlapping different slots is not requested.

**Checked by.**  1. line 483-486.
2. line 490-491.
3. line 493 (same c.i and vr).
4. NOTHING (a C program cannot overlap distinct objects without UB).

**Tried.**  4: a3 f4/f5 padded structs copied local to local: same.

**Open.**  padding bytes are not copied: a later memcmp/byte read of the padding of the copy would differ, not valid-program-visible.
