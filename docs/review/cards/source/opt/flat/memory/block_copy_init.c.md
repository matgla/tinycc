# source/opt/flat/memory/block_copy_init.c

## `tcc_ir_opt_block_copy_init`

- hash: f118fc1a2a
- status: draft
- report: block-copy-init-run-crosses-jump-target.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  A `memset(frame slot, 0, N)` followed by a run of at least two constant stores into the same
slot becomes one `BLOCK_COPY` from a const image in `.rodata` (or `.data`); the call and its parameters are
NOPped, the first store becomes the `BLOCK_COPY`, the other stores are NOPped, and it returns the number of
blocks rewritten.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The call is a zero-fill memset whose size is a constant, positive and a multiple of 4.
2. The memset writes the region `[base_offset, base_offset + total_size)` of this function's frame.
3. Every store folded into the block writes only inside that region.
4. Nothing between the memset and the last folded store reads or writes the region except the folded stores.
5. No instruction from the memset's first parameter to the last folded store has a predecessor other than the
   memset's straight line.
6. Each folded store writes exactly the bytes its destination's type says, and they are the source constant's
   bytes, little-endian.
7. The source constant, widened to the destination's width, is `irop_get_imm64_ex(src)`.
8. A folded store's destination is one plain scalar slot: not a struct, not a complex pair.
9. A symref source is the symbol's address, not the value stored at it.
10. A symref store is a whole 4-aligned word, and no later store of the run writes a byte of a word that already
    holds a relocation.
11. The relocation's symbol has an ELF entry, and the linker adds the image's word to it.
12. The bytes of the region that no store writes are zero.
13. Two images may share one symbol only if their bytes and their relocations are equal.
14. A block that holds a relocation goes into a section that can carry one.
15. The new `BLOCK_COPY` names the frame slot that the memset and the stores named.
16. The folded stores are not accesses to a volatile object.
17. At least two stores are folded, and a block over 1 KiB is emitted only when the image costs no more than the
    code it replaces.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

1. 162-173 (`ir_opt_helper_table_name`, `ir_opt_memset_params`), 177-193 (fill is IMM32 0, size is IMM32,
   `total_size > 0`, `total_size & 3`).
2. 195-200: the destination is `IROP_TAG_STACKOFF` with `vreg < 0` and `base_offset & 3 == 0`. NOT checked:
   `!param_dest.is_lval` - NOTHING; `!param_dest.is_param` and `base_offset < 0` - NOTHING.
3. 228-231.
4. 216-219 (a NOP is skipped, any other op ends the run), 224-226 (the destination is a local frame lvalue and
   not volatile).
5. NOTHING: `is_jump_target` is never read, and 216-217 skip a NOP without looking at it.
6. 126-143 (`bci_store_width`), 236-238 (the constant tags), 271-274 (the bytes).
7. 271 gives the full value for I64, F32 and F64; for an IMM32 it is the sign extension of
   `irop_get_imm64_ex` (`source/ir/tccir_operand.c:1853-1855`) whatever `st_src.is_unsigned` and the
   source's own width are - NOTHING.
8. 126-143 reject `IROP_BTYPE_STRUCT` (the default returns 0) but read only `irop_is_64bit` and the btype,
   while `irop_needs_pair_w` (`source/ir/tccir_operand.c:1803`) also answers yes for `is_complex`, which is
   2 or 4 times as wide - NOTHING.
9. 234 tests `st_src.is_lval` only, not `symref->flags & IRPOOL_SYMREF_LVAL`, which
   `source/ir/frame_dfe.c:972` and `source/opt/util/const_eval.c:357` test - NOTHING.
10. 239-243 (a whole aligned word), 246-250 (a relocation's word is not written again).
11. 262-267 (the addend goes into the image, `BciReloc`), 97-99 (`put_extern_sym2` when `sym->c <= 0`,
    `greloc(..., R_DATA_PTR)`).
12. 192 (the fill is 0), 208 (`memset(image, 0, total_size)`).
13. 68-84 (size, hash, `nrel`, `memcmp` of the section bytes, `bci_rel_equal`).
14. 286 (`data_section` when the block holds a symref and `.rodata` is shared).
15. 289 (`irop_make_stackoff(-1, base_offset, 1, 0, IROP_BTYPE_INT32)`) and 224 (the stores' destinations are
    STACKOFF with `vreg < 0`); nothing compares the memset's vreg with the stores' or with -1 - NOTHING.
16. 225 (`tcc_ir_access_is_volatile(ir, st_dest)`) - but see Open.
17. 277-282.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 5 (the known bug `block-copy-init-run-crosses-jump-target.md`): `out/k_known.c`, the program of that report,
  is judged `hit`; `irexec` names `block_copy_init`, -O1/-O2/-Os print `00000001` where the hosts and tcc -O0
  print `00001234`. Two programs of my own that jump into the run, `out/k_first.c` and `out/k_first2.c`, were
  judged `missed`: the pattern only arises from an initializer, whose memset and stores cannot be separated by a
  label in C, and an explicit `memset(&x, 0, sizeof x)` puts its address in a vreg
  (`T7 <-- Addr[StackLoc[-92]]`, `PARAM0[call_0] T7`) so 195 rejects it.
- 2, `!param_dest.is_lval`: `out/b6_lvalparam.c` - `memset(q, 0, sizeof y)` through a pointer local held in the
  frame; the passes resolve it to `T7 <-- Addr[StackLoc[-92]]`, so the pass never sees an lvalue STACKOFF
  destination. Every initializer program gives `PARAM0[call_0] Addr[StackLoc[-N]]`.
- 2, `is_param` and `base_offset < 0`: `out/b2_paramstack.c`, `out/b3_param2.c`, `out/b5_manyparams.c` - a
  by-value struct parameter that is stack-passed and then memset and stored keeps a parameter vreg (`&P0`, `&P4`,
  `&P8`), so no `is_param` STACKOFF reaches 195 or 224.
- 7: `out/b2_i64.c`, `out/b7_u64.c` - a 64-bit field gets an I64 pool source (`#4294967296`,
  `#4294967295`), never an IMM32 into an 8-byte destination. Both judged `same`.
- 8: `out/b2_complex.c`, `out/b2_cdouble.c` - a `_Complex` constant is two scalar stores, so no `is_complex`
  destination reaches the run. Both judged `same`.
- 9: `out/b3_label16.c`, `out/b4_symref.c`, `out/b5_reloc.c`, `out/b8_big.c` - every symref source has
  `is_lval` clear and pool flags 0; the relocations resolve for a global, for `&arr[2]` and for a computed-goto
  label, and two functions with the same initializer share one image symbol. All judged `same`.
- 15: every program above; all frame operands carry vreg -1 and nothing in `source/` builds -2..-16.
- 6, 10, 11, 12, 13, 16 (the paths, not the guards): `out/b2_complex.c`, `out/b2_cdouble.c`, `out/b2_i64.c`,
  `out/b2_ldbl.c`, `out/b3_label16.c`, `out/b4_symref.c`, `out/b5_reloc.c`, `out/b8_big.c`,
  `out/b10_ptrfold.c`, `out/b11_volatile.c` all judged `same`; `out/b9b_relocoverlap.c` (a short store over a
  relocation's word) and `out/b6_bitfield.c` (bitfield stores, which have vreg sources) both `same`.

**Open.**  What was not looked at or is not clear; or nothing.

- `out/b11_volatile.c`: `volatile struct S x = {1, 2};` is folded - the memset and both stores become one
  `BLOCK_COPY`, so a volatile object is written once instead of three times. 225 asks
  `tcc_ir_access_is_volatile`, which is `ir->func_has_volatile_access && irop_access_is_volatile(op)`
  (`source/ir/tccir.h:1392`), and it answers 0 for these stores. Only a debugger or a signal handler can see the
  difference, so no judged program; the marking, not line 225, is where the qualifier is lost.
- Lines 216-217 skip a NOP inside the run without reading `is_jump_target`; that is the same gap as 5 and I
  could not put a label on such a NOP from C.
- Line 282 never ran: `out/b8_big.c` is 1204 bytes with 301 stores, so `nstores * 6 >= total_size`.
- The image symbol is `VT_PTR | VT_CONST | VT_CONSTANT` with `ref == NULL` (101-106); I did not look for a later
  pass that reads `sym->type.ref`.
- Not tried: a relocation whose target symbol lies in the same section as the image, and `share_rodata` on and off
  as separate cases.
- The 117 lines of the function were read in full; no range was left out.

## `bci_hash`

- hash: 988d94e9d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  FNV-style hash of image bytes and relocation (off, sym pointer); only a prefilter for dedup.

**Needs.**  none beyond the types (a collision costs only a failed compare).

**Checked by.**  trivial: bci_image_sym compares hash, then bytes and relocs in full.

**Tried.**  nothing (trivial).

**Open.**  nothing

## `bci_rel_equal`

- hash: 6597001b92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff the nrel relocations of a and b match in off, sym and addend.

**Needs.**  none beyond the types (nrel is equal, checked at line 81).

**Checked by.**  trivial: field-wise compare, so padding is not read.

**Tried.**  p3.c (verifier, 2026-12-10): two functions with the same 136-byte struct image relocated to the same globals reach the match; 4 of 5 lines ran (not 62), judged same.

**Open.**  Sym pointer identity: a freed and recycled Sym at the same address would compare equal; two programs (static locals, block externs) never reached the match line, so not shown.

## `bci_image_sym`

- hash: 015389cbf6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a symbol for a section image holding the given bytes and relocations, reusing an identical earlier image of the same state and section, else emitting it.

**Needs.**  1. A reused image has identical bytes and the same relocation targets, offsets and addends.
2. Entries of a previous TCCState are dropped, never matched.
3. Every reloc sym is bound (c>0) before greloc, also under CODE_OFF_BIT.
4. A reloc target Sym stays the same object while the image is cached (no pointer reuse).
5. The section data is not held across section_add (realloc).

**Checked by.**  1. line 81-82 (size, hash, nrel, memcmp of bytes, bci_rel_equal).
2. line 73-80.
3. line 97-98.
4. NOTHING.
5. lines 87-88 (sec->data read after section_add; no stale pointer kept).

**Tried.**  4: p1.c (block-scope statics in two functions, struct of two pointers + 32 ints) and p2.c (block-scope externs) both judged same; the dedup match lines 76-79, 82-83 were not reached, so a recycled Sym address was not produced. 1: p3.c (verifier) reuses an image with identical bytes and relocs (lines 82-83 ran): same.

**Open.**  Whether a popped block-scope Sym is recycled at the same address for a later reloc target in another function (would return the old image with the wrong symbol); the match path was not exercised.

## `bci_store_width`

- hash: be310a68d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Bytes a STORE writes from the destination type: 8 for 64-bit, 1/2/4 for INT8/INT16/INT32/FLOAT32, else 0.

**Needs.**  none beyond the types (0 makes the caller stop the run).

**Checked by.**  trivial: caller block_copy_init.c:230 breaks on 0.

**Tried.**  p3.c (verifier): long long fields ran the 8-byte path (line 130); same.

**Open.**  INT8/INT16 (lines 133-136) and the 0 default not run (char/short fields of p3.c were merged into word stores).
