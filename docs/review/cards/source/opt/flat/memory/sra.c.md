# source/opt/flat/memory/sra.c

## `sra_forward_const_vars`

- hash: acf7743e2e
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites every plain read (src1/src2) of a VAR whose writes are all STOREs (or, for this run's SRA field VARs, ASSIGNs) of one
constant at one width into that constant; a LOAD of it becomes an ASSIGN of the immediate.

**Needs.**
1. The VAR is not address-taken or volatile and nothing writes it behind the scan's back (LEA, asm in/out, store through a pointer).
2. Every write is an op the scan understands, of one constant, one width; any other writing op (ADD, CALL, LOAD, ...) disqualifies.
3. Writes of one VAR agree on width, and the constant is normalised to that width and signedness.
4. A read that is not a plain full-width value read (other width, slot 0 pointer use, slot 3, non-lval, llocal) disqualifies the VAR.
5. Every read in valid code follows a write (no incoming value: real params are P vregs, not VARs).
6. A VAR written through STORE_INDEXED/POSTINC or as a pointer base (k < first_sra_var, STORE non-local) is not a write of the VAR.
7. Barrel-shift-fused reads keep their register operands.
8. The new immediate carries the read's btype and signedness.

**Checked by.**
1. 1789 (addrtaken/volatile), 1799-1806 (LEA, ASM_INPUT, ASM_OUTPUT) for the operand the helper returns; other ops that write through
   a VAR's address: NOTHING proven (LEA only)
2. 1823-1831 (ok_op, tag, btype), any other dest VAR -> st=2
3. 1827 (btype), 1833-1838 (normalisation by d.is_unsigned)
4. 1866; slot 0 at 1861-1863
5. NOTHING (the argument is that params are not VARs and uninitialised reads are UB; setjmp/longjmp not a hole since all writes agree)
6. 1817-1819, 1861-1863
7. 1876
8. 1890-1893

**Tried.**
- 5: loop reads before first write, params reassigned, setjmp (hosts disagreed: UB), goto into the write, partial structs: same.
- 8/3: signed/unsigned 8..64-bit constants at boundaries (0x80000000, -128, 255, INT64_MIN) as inlined params and SRA fields: same. Lines
  1834-1836 (INT8/INT16 writes) never ran: narrow STORE-written VARs did not occur in any program (params are folded or widened first).
- 1: asm with several "=r" / "+r" outputs on struct fields, tied inputs, inline asm in inlined callees: judged "hit" on e1/f1/f2.c, but
  the same wrong code appears with the `sra` pass disabled and already in the IR dump after `entry_store`/`esp_cleanup`: another pass
  (entry/esp store forwarding over an asm output written through `&p.y`), not this function. Line 1804 never ran (asm VAR operands
  never reached it).
- 2/6: unions (int/short/byte, 64/32), bitfields, 64-bit pairs, memcpy/memset into structs, escaped pointers, struct arrays, nested
  expression statements, va_arg, switch fall-through: same.
- Dead-code only: a VAR holding a constant pointer read as `V***DEREF***` (is_lval non-local) at the same btype would be replaced by
  the constant at 1866/1894 (the check is `!o.is_lval`, not `!irop_is_local`); only a null pointer constant is a valid constant pointer, so the
  read is dead in valid programs. Not shown.

**Open.**  Weak: the narrow-width branches, 1819 (STORE_INDEXED/POSTINC dest VAR) and 1863/1867 never ran. 1866 admits a non-local lval
(pointer deref) read of a pointer-typed VAR as a value read; harmless only because constant valid pointers do not exist. The
asm-through-address hole (entry_store) deserves its own review: out/f2.c ("=r"(p.y) with p = {5,0}; returns 5 instead of 8 at -O1/-O2/-Os).

## `sra_objects`

- hash: b2af094cc1
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Scalar replacement of frame objects (units = merged frame extents): when every reference to a unit is a recognised field access (direct slot, through a single-definition address TEMP, through a followed pointer VAR, a whole copy / sret buffer, or a by-value struct argument), its fields become VARs and the accesses, address arithmetic, copies and call arguments are rewritten; otherwise the unit keeps its memory. Returns the number of changes.

**Needs.**
1. A TEMP taken for a frame address is defined exactly once (or is only a copy / constant offset of such a TEMP) and holds that address wherever it is read.
2. Every use of such a TEMP (or of a VAR holding a frame address) is the base of a non-volatile 1/2/4-byte (or aligned 64-bit) access at a constant displacement, or a followed copy / constant offset, or a recognised whole use (copy helper, sret, by-value struct arg); any other use pins every object it may point to.
3. Every raw frame-slot operand of every live instruction (slots 0-3) counts as a ref and a unit is promoted only if each ref is also an ok_ref.
4. A VAR that can hold a frame address is found completely (copies through TEMPs and VARs, closure), address-taken or volatile VARs are pinned, and a VAR value is "known" only where the dataflow / block-local walk proves one address on all paths; everything else is unknown and pins.
5. The dataflow sees every edge (computed goto, switch tables) and settles, else falls back.
6. Instructions treated as address copies (LEA, ASSIGN, ADD/SUB imm, LOAD of a VAR) really copy the address: the VAR operand is the value, not a dereference.
7. Every write that changes a followed pointer VAR is seen as a definition (including post-increment write-back).
8. Field accesses lie inside the unit, are naturally aligned, do not overlap with different widths, narrow fields are accessed unsigned only, a narrow store's value fits the field (or is masked), 64-bit accesses are 8-aligned doublewords, no doubleword rewrite with a computed goto present.
9. A by-value struct argument becomes one word argument per word only where the ABI places words like consecutive word arguments (size, alignment <= 4, no float, not hard-float), each word comes from one 32-bit (or one narrow unsigned at word start) field, call argc and later argument indices are shifted.
10. Whole-range calls: range inside the unit, no field straddles an end, bytes written by a whole write and passed on by a whole read have fields, copy source and destination are different units (or alike layouts), the other pointer is a non-volatile register value read at the copy with nothing between the argument setup and the call, field copies cost no more than the block copy.
11. The rewrite sees the same units, TEMP roots and ok sets as the analysis; instructions are not renumbered until sra_ins_apply; sret roots keep their address.
12. No frame relayout happened, the unit table covers every frame access, params are never units.

**Checked by.**
1. sra.c: 1998-2005 (defs counted, LOAD_POSTINC marks the pointer TEMP), 2014 (defs[t]==1), 2037-2039; sra_addr_def 1743-1757 (dest not lval).
2. sra.c: 2411-2497 (tbad), 2499-2509 (propagation to the root), 2512-2524 (root copied from a VAR); sra_access_through 1224-1251 (constant index only, non-volatile, 1/2/4 bytes), sra_addr_only_temps 1311-1356.
3. sra.c: 2529-2633 (refs++ for every concrete operand of slots 0-3), 2781 (ok_refs != refs -> bad); sra_slot_bytes 722-738.
4. sra.c: 2090-2116 (vmay closure incl. TEMPs), 2155-2159 (addrtaken / volatile -> vbad 3), 2320-2341 (read pins), 2362-2374 (pin held objects), 2512-2524.
5. cfg.c:121, 174-191, 318 (IJUMP edges to every label); sra.c 2185-2250 (64 rounds, fallback when not settled), 2172 (SRA_DF_MAX).
6. NOTHING. Lines 2107, 2139, 2218, 2295, sra_addr_def 1746-1752 and sra_is_copy_op 1724-1728 test a VAR operand without `!is_lval`; only earlier passes never leaving `V***DEREF*** [LOAD]` as a load source keeps it right.
7. NOTHING for a pointer VAR written back by LOAD_POSTINC / STORE_POSTINC: sra_var_def 1710-1718 excludes them (the TEMP case is handled, 2004-2005). No such instruction exists before sra in any dump I made.
8. sra.c: sra_note_field 328-343 (range, alignment), sra_note_wide 517-528, 2775-2781 (overlap, narrow-signed), 2606-2621 and 2669-2689 (narrow store fits / typed / nofit), 1956-1958 (no_wide for IJUMP), sra_wide_access 771-787.
9. sra.c: sra_struct_param_words 298-319, 2448-2456, 2787-2802 (param-word), 2913-2940 and 3098-3165 (argc, index shift).
10. sra.c: sra_whole_use 1413-1470, 2457-2493, 2720-2748 (range, straddle), 2752-2772 (cost), 2808-2827 (copy-pair alike).
11. sra.c: 2944-2976 (tkeep for sret roots), 2978-3243 (rewrite uses the same toff / tbad / u[].bad), 3245 (sra_ins_apply after the loop).
12. sra.c: 1934 (frame_relaid), 1939-1952 (units from frame_index), sra_concrete 246-255 (params excluded).

**Tried.**
- (6) no program of 30 gave IR with a VAR dereferenced as a load source: grep of `V[0-9]*\*\*\*DEREF` over the -O1/-O2 dumps of all programs in out/ found none (loops with pointer VARs in j1.c, k1.c, k2.c were all pinned conservatively).
- (7) out/l1.c: `*p++` loops over local arrays and structs, `*q++ = *p++` copies: no POSTINC at sra time, same.
- (8) out/a1.c a2.c d1.c d2.c f1.c m1.c: unions of char/short/int/long long/float/double, bitfields, signed and unsigned narrow stores of non-fitting values, sibling scopes with different layouts: same, or the unit declined (mixed-width, narrow-store, alu-operand).
- (9) out/h1.c: by-value structs of 2/3/4 words, padded, narrow members, varargs, mixed with long long arguments, in loops, the same object passed twice: same. out/p1.c narrow-start words from whole copies: declined (param-word).
- (10) out/n1.c o1.c e1.c a3.c: sret into locals, struct copies to and from unknown pointers, between two promoted objects of different narrow layouts, swaps in loops, partial memcpy: same.
- (2, 3) out/c1.c c2.c k1.c k2.c r1.c: pointer VARs reassigned on branches and in loops, VAR copies, pointer swap, `p += 2`, address compare, address stored in a global, variable index, VLA / alloca / va_list in the same function: same.
- inline asm with "+m" operands (out/i1.c): "missed", the function returns before the analysis; proves nothing.

**Open.**  Weak: the programs reached 360-620 of 885 lines. sl_forward, dse and yf_promote promote simple struct locals before sra_objects sees them (out/d1.c n1..n4 show refs=0 PROMOTED), so the narrow-store rewrite 3023-3070 and 3188-3219, field read inside ADD 3076-3092 and 2438-2445, sret slot check 2466-2476, wide through TEMP 2640-2650 never ran. With TCC_DISABLE_PASS=sl_forward the objects reach sra but are declined (mixed-width, narrow-store); I did not push such programs through the judge. No program of mine got an object promoted through a pointer VAR (all pinned: ptrvar-unknown, ptrvar-escape, ptrvar-use), so the dataflow result 2161-2251 and the final walk's followed-copy rule 2333 were exercised only on the pinning side. Computed goto (out/a4.c), setjmp and inline asm "m" operands were not exercised enough. Function is 1330 lines; all of it was read for structure, lines 2377-2410 (call tables) and 2828-2849 (budget) only lightly. No new bug; no known report (sra-const-vars-misses-lea-write is another function) was met.

## `sra_resolve_fields`

- hash: 9105372a73
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  From the per-byte access tables of one frame object (`acc`, `sgn`, `nofit`, `has64`), it decides which bytes start a
field VAR, how wide each is (`width[]`), which accesses lie inside a wider field (`inner`, partial loads and stores), which
narrow fields are read wider than they are stored (combine), the narrow field's sign and `pmask`; it sets `u->bad` when the
object has to stay in memory.

**Needs.**
1. A field at `at` is as wide as the widest access at `at`, except in the combine case, where a narrow field (the only store
   width at `at`) is read by wider loads.
2. Every access that starts inside a field lies wholly inside it, and no 64-bit access starts inside one.
3. Combine only if the stores at `at` have one width, no load is narrower than that store, and the object has no whole-range
   copy or call result buffer.
4. In a combine, every byte of the load that no field covers is never read-dependent (a zero stands for it), and every other
   field in the load's window is stored and loaded at one width and lies inside the window.
5. In a combine, the fields in the window do not overlap the narrow field itself (bytes `at+1 .. at+st-1`).
6. A narrow field has one signedness; a signed one keeps the object in memory (the VAR is read zero-extended).
7. A narrow field's own-width store fits the width (it becomes a plain ASSIGN); a narrower or inner store is masked by the
   rewrite.
8. A narrow field that is stored in part has `pmask` set (its VAR's upper bits are not known zero), so a whole-field read masks.
9. Every index stays inside the tables: `at + width` within the object and within 64 bytes, `b < n`.
10. Partial fields with variable stores only where they pay (cost, gate): only a performance condition, not correctness.

**Checked by.**
1. Lines 393-394 (`W` from the widest of `ld|st`), 417-419 (`w = W` unless combine).
2. Line 425 (`has64[b] || b + mw > at + w`), but it never fires: `sra_note_field` (line 332, `at & (bytes - 1)`) already makes
   every access naturally aligned, so an access starting inside a field always fits in it; lines 427-429 never ran in 25 programs.
   A 64-bit access at the field's own start is `sra_resolve_wide` (line 540: `wide-narrow`, `wide-overlap`), not this function.
3. Lines 398 (single `st`), 404 (`!(ld & (st - 1)) && !whole`).
4. Lines 405-410 (window `b`: no `has64`, `acc[b]` zero or one store width, loads of that width only, `b + fb <= at + top`);
   `acc[b]` zero = no access recorded, so the bytes are indeterminate; a by-value struct passed to a call: the one-field-per-word
   test in `sra_objects` (sra.c 2784-2806); whole copies: `whole` at 404.
5. Not at 405-410 (no test of `b >= at + st`); `sra.c: sra_objects` line 2777 `sra_fields_disjoint` (line 689) rejects it
   ("overlap" in TCC_SRA_DBG; a1.c, a2.c).
6. Lines 469-476 (`sg == 3` bad; `sign[at]` kept); a signed field: `sra.c: sra_objects` line 2779
   `sra_narrow_fields_unsigned` (line 589).
7. Lines 479-484 (`nofit[at] & w` bad); inner and narrower stores: the consumer, sra.c 3028-3031 (`fits`) and `smask` (the
   BFI form inserts only the low bits); `sra_partial_store_padded` leaves the high bits of a word VAR in padding bytes only.
8. Lines 439-443 (`pst` from stores narrower than `w` and stores starting inside); consumers sra.c 3019-3020, 3184-3185,
   `sra_combine` (1546-1565) read it.
9. `sra.c: sra_note_field` line 332; lines 388 and 422/440/444/455 (`b < n`); `sra_n` (145-149).
10. Lines 458-464, 466 (cost only).

**Tried.**
- a1.c, a2.c: half store at 0, byte stores at 1-3, word load: a window field inside the narrow one; combine ran (404-411), the fields-disjoint guard rejected it: same.
- a3.c, a4.c: two half stores, byte store at 1 or 3, word load: partial; same.
- b1.c: word store, signed and unsigned byte and half loads of one word: promoted; same.
- b2.c, b3.c, b4.c: variable partial stores without a whole copy: gate "mixed-width" (or ALU operand) keeps memory: same, hardly any code ran.
- d1.c, d2.c, d3.c, d4.c: union filled by a result-buffer call, then byte and half stores (constant and variable, conditional), signed loads: same.
- e1.c, e3.c, e4.c: the same plus a block copy out (`*p = u.s`), word field with inner byte and half accesses: same; e5.c stayed in memory (address escape).
- f1.c, f2.c, f3.c: narrow half and byte fields with byte or half stores inside, result-buffer call, loops (the `pmask` path ran, 439-443): same.
- g1.c, g2.c: eight small unions (byte / half / word mixes, loops, constant partial stores, signed and unsigned loads): same.
- h1.c: 4-byte structs returned and passed as a word (combine with 1-, 2-, 1+1+2-byte fields, conditional rewrites): same.
- i1.c: 64-bit access with word, half and byte accesses in the same doubleword (split fields): same.
- j1.c: structs with padding, word copy out, half or byte field stores (combine over padding): same.
- k1.c: signed and unsigned loads of one byte, stores of values that do not fit (`nofit`, 481-483 ran): same; the guard keeps memory.

**Open.**  No new bug and no condition without a line, but the evidence is thin: 25 programs, best 57 of 65 lines ran per file; 427-429 are dead
by alignment, 472-474 (`sg == 3`) did not run (the frontend or an earlier pass seems to merge signed and unsigned loads of one byte before SRA, t1 of k1.c), 461-463 only as "mixed-width" rejections.
Condition 5 is guarded only by a later function (`sra_fields_disjoint`): if that call were removed, a half store plus a byte store
inside it plus a word load would be a miscompile; condition 4 for by-value struct parameters rests on another function's word test.
Not attacked: the env knobs (`TCC_SRA_PARTIAL_ONLY`, gate 0/1), objects past 64 bytes, `pair` copies between two promoted objects with partial fields, the
packed-64 rewrite of a split doubleword with an inner partial store. No known bug from docs/bugs was met.

## `sra_op_has_slot3`

- hash: 537de06b29
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Whether an opcode has a fourth operand, excluding legacy UMAAL layout.

**Needs.** none beyond the types.

**Checked by.** none beyond the types (`sra.c:792`).

**Tried.** No program; a negative answer only omits an optional operand.

**Open.** nothing.

## `sra_operand`

- hash: 912870572b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns operand slot 0–3 when present, otherwise `IROP_NONE`.

**Needs.** none beyond the types.

**Checked by.** none beyond the types; opcode flags and the pool bound are at `sra.c:798-805`.

**Tried.** No dedicated program; all judged SRA programs exercised the getter.

**Open.** nothing.

## `sra_function_eligible`

- hash: e6b0ad81f8
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Decides whether SRA may run on this function.

**Needs.** 1. Debug and bounds instrumentation must be absent. 2. Static-chain, captured, nested-function, and returns-twice cases must be excluded. 3. Inline-asm, setjmp, and VLA instructions must be excluded.

**Checked by.** 1. `sra.c:811-812`. 2. `sra.c:813-816`, including `tcc_ir_calls_returns_twice`. 3. `sra.c:817-832`.

**Tried.** All judged programs reached this gate and agreed; no unchecked condition found.

**Open.** nothing.

## `sra_param_at`

- hash: 33e5365774
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Finds the frame offset of a by-value struct source, directly or through a known address TEMP.

**Needs.** 1. A direct source must be a concrete frame slot. 2. An indirect source must be a non-local lvalue TEMP with a known offset. 3. That offset must describe the TEMP's actual single definition.

**Checked by.** 1. `sra.c:844-845` via `sra_concrete`. 2. `sra.c:847-851`. 3. `sra.c:sra_objects` (`defs[t] == 1` and address propagation at 2007-2038).

**Tried.** `byval.c`, `whole_aeabi.c`, and `sret_large.c`: `same`; negative and direct-slot paths ran.

**Open.** nothing.

## `sra_ins_add`

- hash: 450a232406
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Appends a freshly indexed instruction with exactly the operand slots its opcode uses.

**Needs.** 1. The list must have capacity and the anchor must be an existing instruction. 2. The new instruction needs a fresh origin index. 3. Operands must follow the opcode's declared layout, including slot 3 scale where applicable.

**Checked by.** 1. `sra.c:875-886`; every caller anchors at a current instruction. 2. `sra.c:885` via `tcc_ir_fresh_orig_index`. 3. `sra.c:888-895`.

**Tried.** `partial_const_clean.c`, `combine.c`, and `byval.c`: `same`, with insertion and sorting exercised.

**Open.** nothing.

## `sra_relay`

- hash: 503b21b717
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: rewrites

**Says.** Replaces an instruction's opcode and allocates a fresh block for its dest/src1/src2 operands.

**Needs.** 1. The replacement opcode must not require a fourth operand. 2. Its supplied operands must already implement the original access. 3. The existing origin index must remain valid for the rewritten instruction.

**Checked by.** 1. All callers use only ASSIGN, AND, OR, SHL, SHR, SAR, PACK64, or BFI, none of which takes slot 3. 2. The field rewrite callers at `sra.c:667-685`, `912-967`, and `1539-1578` construct the equivalent values. 3. BFI deliberately attaches its parameters to that index at `sra.c:1051-1059`.

**Tried.** `partial_const_clean.c` and `pair_copy.c`: `same`.

**Open.** nothing.

## `sra_extract`

- hash: b08465f799
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Rewrites a narrow low-byte load from a wider field into a mask or a left/arithmetic-right shift pair.

**Needs.** 1. The access must start at the field's low byte and be narrower than a word field. 2. Unsigned reads need the low-bit mask; signed reads need extension from the accessed width. 3. Shift counts must be valid.

**Checked by.** 1. `sra.c:3039-3046` and `3206-3215` establish `0 < bytes < width <= 4` at the field start. 2. `sra.c:919-927`. 3. The same bounds make `32 - 8 * bytes` equal 16 or 24.

**Tried.** `pair_copy.c`: `same`, unsigned extraction path; the signed path is fixed by the same bounds and shift formulas.

**Open.** nothing.

## `sra_partial_load`

- hash: 52341ea529
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Rewrites a load of a byte range inside a word-sized field into shifts and, where needed, a mask.

**Needs.** 1. `[d,d+bytes)` must lie inside a field of width at most four. 2. Unsigned extraction must clear bits above the result, while signed extraction must extend the selected sign bit. 3. The inserted operations must precede the rewritten load.

**Checked by.** 1. `sra.c:3018-3031` and `3182-3198` use `fstart` and the validated field layout. 2. `sra.c:944-967`; top-of-word unsigned loads need no final mask, all others use one. 3. `sra_ins_add(..., after=0)` at `sra.c:953-954` and `963-965`, ordered by `sra_ins_cmp`.

**Tried.** `partial_const_clean.c` and `pair_copy.c`: `same`, including signed and unsigned partial-load branches.

**Open.** nothing.

## `sra_partial_store_padded`

- hash: ebe454d61b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Replaces a partial word-field store by a shifted definition when every untouched byte is padding.

**Needs.** 1. The containing field must be one word within the 64-bit padding map. 2. Every byte outside the store must be padding. 3. The value must be placed at bit `8*d`, with only stored bits relevant.

**Checked by.** 1. `sra.c:978-979`. 2. `sra.c:980-982`. 3. `sra.c:983-998`; constants are masked before shifting, while nonconstant high bits occupy only padding.

**Tried.** `partial_const_clean.c` reached the rejection side; `padded_aeabi.c` agreed but did not reach an accepted padded rewrite. The acceptance condition is fully checked at 978-982.

**Open.** Accepted padded-store lowering was not dynamically exercised.

## `sra_partial_store`

- hash: 62e850eaaf
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Rewrites a partial store into preservation of the old field bits and insertion of the shifted, truncated new bits.

**Needs.** 1. The stored range must lie in a word field. 2. The old value must be read before the new definition and all nonstored bits preserved. 3. A nonconstant value must be masked unless its definition proves it fits. 4. Constant folding and shifts must use unsigned arithmetic.

**Checked by.** 1. `sra.c:3018-3029` and `3182-3195`. 2. `sra.c:1009-1012` and `1034-1036`, with the AND inserted before the OR. 3. Caller-computed `fits` at `sra.c:3028-3029` and `3194-3195`, plus `sra.c:1021-1026`. 4. `sra.c:1012-1016` and `1027-1032`.

**Tried.** `partial_const_clean.c`: `same`, including shifted constant stores and the read-modify-write sequence.

**Open.** nothing.

## `sra_partial_store_bfi`

- hash: 0b161712c7
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Rewrites a nonconstant partial store as BFI and records its bit position and width by origin index.

**Needs.** 1. BFI must insert exactly the low `8*bytes` bits at `8*d`. 2. The old field value must remain src1 and the destination must be a fresh definition. 3. Metadata storage must cover the instruction's origin index.

**Checked by.** 1. IR BFI semantics and `sra.c:1047-1050`, `1059`; valid field bounds come from the callers at 3018-3026 and 3182-3192. 2. `sra.c:1044-1050`. 3. `sra.c:1051-1058`.

**Tried.** No accepted BFI case was reached; the constant-store differential test used the OR fallback and agreed.

**Open.** Variable BFI insertion was not dynamically exercised.

## `sra_ins_cmp`

- hash: 987c889c2d
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Orders inserted instructions by anchor, before/after position, then fresh origin index.

**Needs.** none beyond the types.

**Checked by.** none beyond the types; the three-way comparisons are at `sra.c:1064-1069`.

**Tried.** No dedicated program; insertion tests agreed.

**Open.** nothing.

## `sra_field_op`

- hash: 35eeb83a27
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns a nonvolatile stackoff operand for the field VAR at a byte offset, allocating the VAR once.

**Needs.** 1. The offset must belong to the unit. 2. All accesses to one field must reuse its VAR. 3. The requested type and signedness must match the rewrite.

**Checked by.** 1. Callers use validated field starts or `fstart` (`sra.c:3018`, `3182`). 2. `sra.c:1137-1140` and the per-unit `sra_var` table. 3. `sra.c:1140-1142`; types and signedness are explicit at each call.

**Tried.** `partial_const_clean.c` and `combine.c`: `same`.

**Open.** nothing.

## `sra_access_through`

- hash: 8a4d581fe9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a nonvolatile 8/16/32-bit load or store through a known-shape TEMP base and returns its displacement and access operand.

**Needs.** 1. The opcode and base slots must have matching plain/indexed forms. 2. Indexed accesses must have a constant, non-lvalue index and zero/no scale. 3. The access must be scalar, supported-width, non-64-bit, and nonvolatile.

**Checked by.** 1. `sra.c:1226-1234`. 2. `sra.c:1237-1245`. 3. `sra.c:1247-1249`.

**Tried.** `partial_const_clean.c`, `wide_indexed.c`, and the other judged SRA programs: `same`; valid and rejected forms ran.

**Open.** nothing.

## `sra_wide_through`

- hash: 73bac92059
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a nonvolatile 64-bit integer access through a TEMP, with a store value suitable for field definitions.

**Needs.** 1. Base and indexed forms must be well formed. 2. The access must be noncomplex, nonvolatile INT64. 3. A stored value must be a plain TEMP or integer constant. 4. The resulting doubleword must be in bounds and 8-byte aligned.

**Checked by.** 1. `sra.c:1260-1280`. 2. `sra.c:1281-1282`. 3. `sra.c:1283-1290`. 4. `sra.c:sra_note_wide`, especially 517-525, before `sra_rewrite_wide` is allowed.

**Tried.** `wide_through.c` and `wide_indexed.c`: `same`, including plain TEMP stores and rejection paths.

**Open.** nothing.

## `sra_addr_arith`

- hash: e2c0585acc
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes ADD/SUB whose value destination is an address-only TEMP.

**Needs.** 1. The opcode must be ADD or SUB with a value TEMP destination. 2. The destination must be marked address-only.

**Checked by.** 1. `sra.c:1298-1302`. 2. `sra.c:1302`, using `sra_addr_only_temps`.

**Tried.** Exercised by the judged pointer-access programs, all `same`; no unchecked condition found.

**Open.** nothing.

## `sra_addr_only_temps`

- hash: e50c2f8841
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Computes which TEMPs are used only as access bases, fused memory operands, or inputs to address-only arithmetic.

**Needs.** 1. Every actual use must be classified, definitions excluded. 2. ADD/SUB inputs are safe only when their result is also address-only. 3. Disqualification must reach contributing address chains. 4. The separate escape scan must still pin an object for any non-access use.

**Checked by.** 1. `sra.c:1321-1352`, with `sra_operand` and 1338-1339. 2. `sra.c:1345-1346` via `sra_addr_arith`. 3. The monotone rescan at `sra.c:1318-1354`; independently, `tbad` propagation at `sra.c:2499-2508` is unbounded. 4. `sra.c:2411-2497` performs that independent scan.

**Tried.** `addr_field.c`, `wide_indexed.c`, and the other pointer programs: `same`.

**Open.** The eight-round cap can leave a missed optimization on a long cyclic chain, but the independent `tbad` scan prevents that from authorizing an escaping object; no correctness hole found.

## `sra_call_kind`

- hash: a2b591a11f
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Classifies only void calls to the four aligned AEABI memcpy/memmove helpers as whole-copy operations.

**Needs.** none beyond the types.

**Checked by.** none beyond the types; opcode and exact helper-name checks are at `sra.c:1400-1406`.

**Tried.** `whole_aeabi.c` and `whole_precompute.c`: `same`; a negative answer is safe.

**Open.** nothing.

## `sra_whole_use`

- hash: 8d70572cab
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a struct-result destination or a copy-helper argument whose entire pointed-to range is accessed by the later call.

**Needs.** 1. The call id must be valid and the call later than the argument. 2. Copy arguments must be unique, have a positive bounded constant length, and have a plain TEMP as the other pointer. 3. The other side must be nonvolatile. 4. No unrelated instruction may intervene between the arguments and call. 5. SRET recognition must be argument zero with a known size greater than four.

**Checked by.** 1. `sra.c:1417-1423`; valid frontend call numbering is supplied by `sra_objects`. 2. `sra.c:1426-1440`. 3. `sra.c:1442-1447`. 4. `sra.c:1448-1456`. 5. `sra.c:1463-1467`.

**Tried.** `whole_aeabi.c` and `whole_precompute.c`: `same`, reaching the copy checks and conservative intervening-instruction rejection; `sret_large.c`: `same`.

**Open.** An accepted copy replacement was not dynamically reached; no missing acceptance guard was found.

## `sra_fill_gaps`

- hash: 6d5573cb4b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Adds aligned unsigned fields for otherwise uncovered bytes in a whole-written range that will later be read.

**Needs.** 1. Existing fields must be marked covered without duplication. 2. New fields must fit in the range and avoid covered bytes. 3. The requested range must lie inside the unit and `SRA_MAX_BYTES`.

**Checked by.** 1. `sra.c:1476-1486`. 2. `sra.c:1488-1498`. 3. `sra.c:2720-2738`; the caller rejects an invalid range and calls only for a good unit.

**Tried.** No gap-filling rewrite reached; boundary and coverage logic checked statically against its caller.

**Open.** Gap filling was not dynamically exercised.

## `sra_range_clean`

- hash: e1f18bfdda
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reports whether any existing field crosses either boundary of a whole-access range.

**Needs.** 1. Both a field beginning before the range and one beginning inside it must be detected when its end crosses a boundary. 2. The range must be valid.

**Checked by.** 1. The two clauses at `sra.c:1505-1509`. 2. `sra.c:2720-2727` and the `!bad` caller at 2743.

**Tried.** `sret_large.c`: `same`, reaching the accepting scan.

**Open.** nothing.

## `sra_width_btype`

- hash: ca6410a3c6
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Maps field widths 1 and 2 to INT8/INT16 and other field widths to INT32.

**Needs.** none beyond the types.

**Checked by.** none beyond the types (`sra.c:1516`).

**Tried.** No dedicated program.

**Open.** nothing.

## `sra_new_temp`

- hash: 34b3255e51
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Allocates a fresh unsigned TEMP operand of the requested type.

**Needs.** none beyond the types.

**Checked by.** none beyond the types (`sra.c:1521-1523`).

**Tried.** No dedicated program; insertion tests agreed.

**Open.** nothing.

## `sra_slot_op`

- hash: f5f236efcc
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Constructs a nonvolatile unsigned lvalue operand for a frame slot at a given offset and type.

**Needs.** none beyond the types.

**Checked by.** none beyond the types (`sra.c:1529-1533`).

**Tried.** No dedicated program.

**Open.** nothing.

## `sra_combine`

- hash: e5e7790097
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Builds a wider load from adjacent narrow field VARs, masking polluted fields and sign-extending a signed narrow result.

**Needs.** 1. The field layout must permit this wider load and each covered field must start in the requested range. 2. Each field must be shifted by its byte distance and fields with polluted upper bits masked first. 3. Uncovered bytes must contribute zero, and signed results must be extended only after assembly.

**Checked by.** 1. `sra.c:sra_resolve_fields` (399-413) and `sra_covers_more` at the callers. 2. `sra.c:1546-1567`, including both `pmask` tests. 3. Zero-initialized absent fields follow the caller's field layout; `sra.c:1569-1577` performs the final extension.

**Tried.** `combine.c`: `same`, exercising adjacent byte/halfword assembly.

**Open.** nothing.

## `sra_covers_more`

- hash: 7f5a2059a0
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reports whether a read extends past its first offset onto another declared field.

**Needs.** none beyond the types.

**Checked by.** none beyond the types; the bounded scan is at `sra.c:1584-1587`.

**Tried.** `combine.c`: `same`; a negative answer selects the ordinary field-load path.

**Open.** nothing.

## `sra_expand_pair`

- hash: ee62800941
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Replaces a copy between two promoted objects with field loads and definitions/stores at matching offsets.

**Needs.** 1. Source and destination layouts and widths must match over the whole range. 2. Narrow polluted source fields must be masked before their definition. 3. Word stores must remain slot definitions, while narrow/64-bit copies must be ASSIGN definitions. 4. The copies must be inserted before the removed call.

**Checked by.** 1. `sra.c:2811-2817` checks bounds, range cleanliness, and width equality. 2. `sra.c:1604-1609`. 3. `sra.c:1611-1615`. 4. `sra_ins_add` uses `after=0` at 1604-1614 and the call is removed at 2963-2965.

**Tried.** `whole_aeabi.c` and `whole_precompute.c` were rejected before pair expansion and agreed; layout equivalence was checked statically.

**Open.** Accepted pair expansion was not dynamically exercised.

## `sra_var_pos`

- hash: 0d7d6f8013
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the bounded position of a VAR virtual register, or -1 for any other operand.

**Needs.** none beyond the types.

**Checked by.** none beyond the types (`sra.c:1702-1705`).

**Tried.** No dedicated program; pointer-copy tests exercised it and agreed.

**Open.** nothing.

## `sra_var_def`

- hash: 84e3576b9c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Identifies a VAR defined by a value destination or by a plain STORE into its own local slot.

**Needs.** 1. Non-store definitions must have non-lvalue, non-LLOCAL destinations. 2. Indexed and post-increment stores must not count as such definitions. 3. A plain STORE counts only for a local slot, and the resulting VAR position must be bounded.

**Checked by.** 1. `sra.c:1712-1717`. 2. Explicit exclusions at `sra.c:1712-1713`. 3. `sra.c:1715-1717` via `sra_var_pos`.

**Tried.** `wide_through.c`, `wide_indexed.c`, and pointer-copy tests: `same`, including both acceptance and rejection.

**Open.** nothing.

## `sra_is_copy_op`

- hash: 5591067f64
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes LEA, ASSIGN, LOAD of a VAR value, and ADD/SUB as the operations through which pointer analysis may propagate an address.

**Needs.** 1. A LOAD source must denote a bounded, non-LLOCAL VAR. 2. ADD/SUB offsets must be validated separately. 3. The caller must separately validate the source and resulting unit.

**Checked by.** 1. `sra.c:1724-1727`. 2. `sra.c:sra_offset_by`, called by the dataflow at 2145-2146 and 2309-2311. 3. `sra.c:2102-2148` and the subsequent use-specific checks.

**Tried.** `addr_field.c`, `whole_precompute.c`, and wide-access programs: `same`.

**Open.** nothing.

## `sra_ins_apply`

- hash: de7e8cd04a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Splices the instructions SRA collected ahead of or after their anchors and renumbers jump targets, switch
tables, labels and frame scopes to match.

**Needs.**
1. Every JUMP/JUMPIF to anchor i lands on the first instruction added ahead of i (else on i), never on one added after i-1.
2. Every switch table entry and default is renumbered the same way.
3. Labels (`&&l`, static label tables) keep naming the same program point.
4. No other way in (asm goto, setjmp re-entry) or other index-keyed state is left stale.
5. `is_jump_target` is on exactly the instruction a jump now lands on.
6. Instructions at one anchor and side keep the order they were created in (defs before uses).
7. The new array has room for nn instructions.
8. Frame-object scope ends and starts still cover the code that uses the object.
9. An instruction added "after" has an anchor that falls through.
10. An instruction added ahead of an anchor does not break a hidden link with the instruction before it (CMP flags
    read by SELECT/SETIF/JUMPIF).

**Checked by.**
1. 1087, 1102, 1103-1111
2. 1113-1121
3. 1079, 1129 (`frame.c: tcc_ir_frame_scope_remap`, new orig_index from `sra.c: sra_ins_add`)
4. `sra.c` line ~810-838 bails on asm, SETJMP/NL_SETJMP, returns-twice, VLA, debug, bounds, nested functions;
   side tables are keyed by orig_index and new instructions get fresh ones
5. 1088, 1093, 1096-1097
6. 1080 with `sra.c: sra_ins_cmp` (orig_index from `ir/gen/put.c: tcc_ir_fresh_orig_index`, monotonic or error)
7. 1122-1126
8. 1129
9. `sra.c: sra_rewrite_wide`, the call-argument split and `sra_expand_whole` anchor "after" only on stores,
   FUNCPARAMVAL and sret calls (read, not tested by a line here)
10. NOTHING

**Tried.**
- 10: ternaries over split 64-bit fields (e.c) and narrow union fields (b.c, h.c; SRA inserted nothing in these two):
  same / missed. The SELECTs seen in the e.c dump take constants; no SELECT with a field-slot operand was produced.
  I did not check the dump for an insertion between a CMP and its reader.
- 1, 2, 5: loop and switch over split fields (d.c): same, switch lines ran.
- 3: static `&&` table (e.c cg): same, but not confirmed that anything was inserted at a label (IJUMP turns wide
  rewrites off).
- 7: 60 repeated branch blocks (g.c): same, realloc path ran.
- existing tests 504 (s1.c) and test_sra (s2.c): same.
- a.c, c.c, f.c, i.c: missed (no insertions).

**Open.**
- Struct-argument splitting (FUNCPARAMVAL after) and whole-copy / sret expansion never reached by my programs.
- Condition 8 and the labels-at-insertion case of 3 were only read, not attacked with a targeted program.
- The coverage-check build's `tcc_ir_exec_scope_insert` has no counterpart here; not looked at.

## `sra_rewrite_wide`

- hash: 5c00f50cdc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites one 64-bit access to a promoted doubleword into an access to one 64-bit field VAR, or splits / packs it over two word VARs.

**Needs.**
1. The doubleword at `at` was laid out as one 8-byte field or as a split pair.
2. No other access overlaps it except word fields at +0 and +4.
3. `at` is 8-byte aligned and the doubleword lies inside the unit.
4. The access is a plain, non-volatile, non-complex 64-bit integer lvalue.
5. A write (s == 0) is a STORE, and every other slot is a pure value read.
6. A stored value is a TEMP / vreg value or an integer constant, not memory or an address.
7. A non-constant stored value is really 64 bits wide, so `x SHR #32` is its high word.
8. An IMM32 stored constant means its sign extension to 64 bits.
9. `x` still holds the same value after `lo <- x`, when the SHR reads it.
10. A reader that gets a PACK64 temp reads the fields at the same program point as it read memory.
11. The inserted instructions keep every jump target valid.
12. Changing the op (LOAD / STORE_INDEXED forms, ASSIGN, PACK64) leaves the operands in the slots the new op reads.
13. The fresh 64-bit VAR / TEMP is treated as a register pair by the later passes.
14. The LOAD / ASSIGN -> PACK64 shortcut is taken only for a non-memory 64-bit dest.

**Checked by.**
1. sra.c: sra_note_wide (527), sra_resolve_wide (2709); the caller tests it at 3175. The through-TEMP caller (3001-3002) relies on the unit not being bad.
2. sra.c: sra_resolve_wide (542-554).
3. sra.c: sra_note_wide (521).
4. sra.c: sra_wide_access (773-774), sra_wide_through (1283).
5. sra.c: sra_wide_access (777-778, 788), sra_wide_reader; sra_wide_through (1261).
6. sra.c: sra_wide_access (782-785), sra_wide_through (1287-1288).
7. NOTHING (neither filter looks at the value's btype).
8. NOTHING (relies on `irop_get_imm64_ex` and on how producers build IMM32).
9. sra.c: x is not an lvalue (782-783), and lo / hi are freshly allocated VARs (1138).
10. By construction: the PACK64 is anchored directly ahead of the reader (1211).
11. sra.c: sra_ins_apply (jumps and switch tables); computed goto is excluded by `no_wide` (1956-1958).
12. sra.c: 3008 (indexed forms keep dest / src1 in slots 0 / 1), sra_relay (903).
13. NOTHING here (no interval flag is set; left to later passes).
14. sra.c: 1202-1203.

**Tried.**
- 7: int, unsigned, signed char, unsigned short, bitfield, comparison, popcount, call result, ternary and inlined-function values stored into split doublewords (a.c, g.c, m.c): same. The IR dump of a.c shows a 64-bit TEMP as the stored value.
- 8: 0xFFFFFFFF, 0x80000000, -1 and a sign-extended INT32_MIN, as literals and through constant locals (a.c, g.c): same.
- 13: loops with high register pressure over split and whole 64-bit fields, with calls (b.c, e.c, j.c, k.c): same. j.c reaches only the width-8 path and counts as "missed" for the function.
- Also run: constant and variable stores, indexed and through-pointer access, switch fallthrough and loops (b.c, g.c), signed compares, division and shifts (c.c, i.c): same.

**Open.**
- Line 1213 (LOAD turned into ASSIGN of the packed TEMP) never ran in any program.
- "same" does not prove 7, 8 or 13: they are attacked, not guarded.
- The correctness of sra_ins_apply's remap for other index-keyed side tables, and of PACK64 lowering in the backend, was not reviewed.
- l.c reached none of the function (SRA rejected the object); m.c replaced it. The first m.c run gave "o0" because the program read uninitialised words; the corrected run is "same".

## `sra_offset_by`

- hash: 199d69fe41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns base +/- the constant second operand of an ADD/SUB quad, or SRA_VMIX when it is not a plain imm32 or leaves (-2^24, 2^24).

**Needs.**
1. src2 is a plain 32-bit immediate (not a load of memory, not a symbol/i64).
2. The sum is computed without wraparound and stays in range, so it still names a slot offset.
3. q->op is ADD or SUB (anything else would be treated as SUB).
4. base is a known frame offset and the ADD/SUB's src1 is that address (not an lval).

**Checked by.**
1. sra.c:1735 (tag and is_lval).
2. sra.c:1737-1738 (int64 math, range test).
3. callers: sra.c:2142-2144 test `q->op == ADD || SUB` before calling.
4. callers: sra.c: sra_objects (the `!a.is_lval` and temp/var lookups before the call); a constant in src1 with the address in src2 is not followed, which is safe (VMIX/pin).

**Tried.**  p1.c: pointer VAR walked by `p+1`, `p-1`, `p-=1` through branches, in struct and array objects; same at every level.

**Open.**  The width of the ADD/SUB (a narrower dest than 32 bits) is not tested here; not attacked.

## `sra_addr_def`

- hash: 7848e0c475
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the TEMP position that q defines when q is an address-producing op (LEA, ASSIGN, ADD, SUB, or LOAD of a pointer VAR value) with a plain value dest, else -1.

**Needs.**
1. The op is one of the copy/offset forms; a LOAD reads a VAR's value, not an llocal or memory.
2. The dest is a value TEMP in range, not an lval store.

**Checked by.**
1. sra.c:1746-1754.
2. sra.c:1756 (d.is_lval, sra_temp_pos bounds).
The callers still demand a single definition (defs[t]==1) and check the src operands (sra.c:2013-2040); that is not this function's job.

**Tried.**  p1.c ran all 10 lines of it at every level, no difference.

**Open.**  Nothing beyond the callers' src checks.

## `sra_vdef`

- hash: 4703be5a47
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: binary search of the instruction-sorted array for the entry whose i equals the given index, or NULL.

**Needs.**  none beyond the types (the array is sorted by i, which the builder at sra.c:2079 guarantees by scanning in order).

**Checked by.**  sra.c: sra_objects builds vdefs in instruction order.

**Tried.**  none; trivial.

**Open.**  nothing.

## `tcc_ir_opt_sra`

- hash: 4d107cb357
- status: draft
- report: sra-const-vars-misses-lea-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs object SRA then constant forwarding of VARs when optimizing and the function is eligible; records the range of new field VARs; returns the change count.

**Needs.**
1. Not run when the function has asm, setjmp, VLA, nested functions/static chain, debug or bounds checking.
2. first_var is taken before sra_objects so only fresh VARs are trusted as fully seen.
3. sra_forward_const_vars sees every write of a VAR (the one rule it relies on).

**Checked by.**
1. sra.c:3285 with sra_function_eligible (809-835) and tcc_ir_calls_returns_twice.
2. sra.c:3287.
3. NOTHING for writes through a LEA'd address: sra.c:1799 only marks the VAR of a LEA when the LEA operand is the VAR itself; the known open report sra-const-vars-misses-lea-write.md covers it.

**Tried.**  Did not reproduce the open report. p1.c ran 6/8 lines (the early return and sra_var_lo/hi branch not reached), no difference.

**Open.**  The sra_var_lo/hi branch (3291) was not attacked; a run with several field VARs and a later pass reading them was not tried.
