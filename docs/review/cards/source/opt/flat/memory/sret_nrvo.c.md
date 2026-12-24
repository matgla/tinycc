## `nrvo_uses`

- hash: 4e15d8b85d
- status: draft
- report: nocapture-param-bit-is-vreg-position.md, nocapture-pointer-word-ignores-longjmp-edge.md, sret-nrvo-merged-objects-compare-equal.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Which tracked frame ranges (or incoming parameter values) have an address that leaves the places it can be
followed, which are used as struct-return buffers, and optionally which instructions access them.

**Needs.**
1. Every operand that can carry or use an address is looked at.
2. A vreg that receives an address is tainted for every read of it, around loops too.
3. An address put into memory, returned, or given to an op not known to keep it in a vreg is an escape.
4. Every way of naming an address inside a tracked range is recognised as that range, its one-past-the-end address too.
5. A frame word followed flow-sensitively is touched only by accesses the filter sees.
6. Every path from a store of such a word to a read of it is a CFG edge.
7. The parameter bit set for a callee is the bit the caller tests.
8. A callee's `param_nocapture` bit holds for the body that runs.
9. Nothing outside the IR reaches the frame (asm, nested functions, computed goto).
10. A callee does not keep the address of its struct-return buffer (not counted as an escape).
11. A copy or fill helper keeps no argument, and what it returns is followed.
12. A reached limit (32 rounds, 131072 word-blocks, 64 ranges, 32 parameters) answers "unknown".
13. An instruction that only inspects an address (CMP, TEST_ZERO, SETIF) does not tell two tracked objects apart: a caller that gives them
    the same bytes takes "no escape" as a proof that nobody can see it.
14. A bit of the mask stands for a named parameter: a variadic argument has none.

**Checked by.**
1. Operands 0-2, and 3 for `tcc_ir_op_is_mac` (`nrvo_operand`).
2. Lines 950-953 (`changed |= read[def]`), rounds repeat.
3. Lines 859, 922, 942-953 and the final `else`.
4. Line 830 (`nrvo_off_mask`, `[lo, hi)`): NOTHING for an address folded to `hi`.
5. Lines 708-716 (address inside `[lo, hi)`, partial write): NOTHING for an address folded to `hi`. A misaligned word-size INT32 store is
   a word of its own (the first loop takes every offset), and a read takes the state of every word it overlaps (the `mem_state` loop),
   so it is covered. `volatile` matters only with 6.
6. NOTHING (report: longjmp).
7. NOTHING (report: vreg position).
8. `tcc_ir_analyze_param_nocapture`: `VT_STATIC`, not weak.
9. `nrvo_frame_hidden` / `nrvo_frame_hidden_ex` in the callers.
10. The C language: a callee cannot name its return object (convention in the file's head comment).
11. Line 896 (by name), lines 926-936 (`memret`).
12. Line 984 sets `bad` and `esc`; the word limit drops the words, so a store to them escapes; callers batch by 64
    (`tcc_ir_sret_dealias`); `tcc_ir_analyze_param_nocapture` masks to 32.
13. NOTHING: `nrvo_inspects` (656) drops the value, and `nrvo_merge_ok` does not ask. Report. `tcc_ir_sret_dealias` gives no two objects the same bytes.
14. NOTHING: `valid` has `ir->next_parameter` bits, which is more than the named arguments when a struct takes several (report: vreg position).

**Tried.**
- 4: `g = &s.a[4] - 4` before `s = make()`: the call got a fresh buffer. `g = &t.a[64]` before `u = t`: the merge was refused,
  "an address escapes". Which operand form saved either was not established.
- 5: `e = &s.w[1]; g = e[-1]` in a static callee: the IR is `Addr[StackLoc[-8]] ADD #4`, so the base address is inside the
  word's object and the word is not followed.
- 7: `long long` and `double` parameters before the pointer: positions matched the argument indices. A struct of 36 bytes too. Structs of 5, 8
  and 12 bytes and `_Complex` do not match: wrong, in the report. 14: a variadic argument behind a struct: wrong, same report; behind an `int`: right.
- 5: `w[0] = p; g = e[-1]` with `e = w + 1`, and a loop down from `&w[2]`: right. In the first the load is `StackLoc[-8]` by the time of the analysis.
  A `volatile` pointer without `setjmp`, a pointer in a packed struct, a union copied byte by byte: right, the parameter's bit is an escape.
- 2, 3: the pointer as sixth argument (on the stack), inside a struct passed by value (one or two words), through `long long` arithmetic: right, escapes seen.
- 13: the addresses compared in a `static` callee: right, the call touches both objects.

**Open.**  Conditions 4 and 5 with an end address in other shapes; `memcpy` of an object that holds an address (8, 10, 11 were read, not
attacked); `u->ref` / `u->ind` as `nrvo_merge_ok` uses them; the consumers `tcc_ir_frame_range_escapes` and `tcc_ir_sret_dealias` were only
lightly attacked; 13 in other passes that let two objects share bytes.

- verified: Claude Opus 5.5, 2026-12-03: needs 13 and 14 were missing and are bugs (13 has its own report, 14 belongs to the vreg position one); both
  reports of the card reproduce; the vreg position report was too narrow; the misaligned case under 5 is covered by the code.

## `tcc_ir_opt_sret_nrvo`

- hash: 2fdc374a89
- status: draft
- report: nrvo-overaligned-local-loses-alignment.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a function returning a struct through the caller's buffer P0, builds the returned local (and locals copied whole into it) directly in *P0 and removes the copies out, rewriting every access of the local to P0 + disp.

**Needs.**
1. The result buffer is aligned at least as the local was (declared alignment of the object and of merged objects <= alignment of the return type).
2. P0 is used for nothing but the copies out (no read, no write, no pass to a call).
3. After each copy out only a return follows (no cleanup code reads or changes the object afterwards).
4. All copy-outs have the same size; the one copied from a pointer or of other size aborts.
5. No other object's bytes or address are observable as distinct from the family's (addresses compared: known bug).
6. An escaped address of the family is not reached by a callee that gets family bytes as its sret buffer; no other object is merged into escaped bytes.
7. Lifetimes of merged objects do not meet (nrvo_merge_ok, not in code.md).
8. Every reference to the object has a shape the rewrite handles (no volatile, no struct-valued lval, no block copy).
9. The caller never passes the buffer address to anything the callee can also reach (caller side: sret buffer by a fresh temporary when addresses escape).

**Checked by.**
1. NOTHING
2. sret_nrvo.c 2276 nrvo_p0_only_copies; 2211 (write of P0 vreg)
3. 2251-2275 (only NOPs, one forward JUMP, then RETURNVOID)
4. 2222-2227
5. known bug sret-nrvo-merged-objects-compare-equal (nrvo_uses drops compare operands); no line
6. 2303-2328 (only when u.esc; nobj>1 forbidden)
7. nrvo_merge_ok (2173; not reviewed)
8. 2345-2373
9. 1302 nrvo caller-side function (not reviewed here); tested only

**Tried.**
- 1: `_Alignas(8)`/`aligned(8)` local, caller buffer at offset 4 in a struct: hit, out/nrvo_overaligned_local.c (q5.c, q4.c).
- 3: cleanup attribute on the returned local (q3.c): pass does not fire, hosts disagree among themselves, nothing proved.
- 9: `g = f()`, `s = f(&s)`, `*p = f(p)`, `w.in = f(&w.in)`, `s = f(s)`, `s = f(mk(s.a))`, `(w = h(&w)).c`, ternary of calls (p1, p5, q1 a-m: global/local/array/struct/uintptr_t/loop-carried escapes): same.
- 6/7: copy of a local into a member then writes to either, later reads of the other (p2, p3, p8), escape + merge + callee reading the old value (p9 f-f4): same, merges refused ("lifetimes meet", "address escapes").
- 8: field values as call arguments, 64-bit, double, float, char, short, variadic (q2, p6): same.
- Multiple return paths, `?:` return, switch, goto, loops (p3, p4, p7): same.
- Partial-payload merge of a larger frame object into a member (q6): merge never happened.

**Open.**  Weak on lines 2305-2326 (escape with an sret callee reaching the family): never ran, the front end gives fresh buffers so the shape was not found. 2392-2414 (memcpy4 retarget), 2459-2463 (disp ADD), 2480-2495 (64-bit indexed rewrite) ran only partly or not. nrvo_merge_ok, nrvo_uses, nrvo_lower_fills internals and nrvo_frame_hidden not reviewed. A zero fill lowered by nrvo_lower_fills was not attacked.

## `nrvo_access`

- hash: df60c63f07
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** For instruction `j`, fills `acc` with the bytes of *P0 (granules of the span) that `j` reads, writes and writes whole, through the objects of `ov` (`ov` = the candidate S alone, or the family without it); anything unresolved counts as all when the address is one the use analysis marked (`unknown`).

**Needs.**
1. An instruction that touches no object of `ov` records nothing; one that touches any is not skipped.
2. Every read of a byte of an object is in `rd`, with its full width (1, 2, 4, 8, whole struct).
3. Every write is in `wr`, and `kill` only for bytes written whole.
4. Taking an address records no access.
5. An access through an address the function cannot place (`&obj + k` through TEMPs and VARs, constant index) records all bytes read and written, never nothing.
6. `unknown` is set exactly when an address of the objects may be dereferenced by `j`.
7. Copy and fill helpers: size is an immediate (else all or nothing proven safe), destination bytes written whole, source bytes read, a symbol or P0 as argument is no access, anything else all.
8. A copy out to P0 reads only bytes the caller can see (member bytes of the return type).
9. A call whose result buffer is in the objects writes exactly that buffer, reads nothing there, and gets no other address of the objects.
10. A call with any other address of the objects reads and writes all.
11. A by-value argument read from a frame slot reads that slot (whole struct: to the end of the object); one read through a vreg lvalue reads all.
12. Indexed access: offset is base + (index << scale) with the constant index sign-extended, width from the stored value / loaded destination.
13. Post-increment and non-constant index: all, when unknown.

**Checked by.**
1. 1735 (`u->ref[j] & ov`, from `nrvo_uses`); 1841, 1850, 1858-1859 (`continue`).
2. 1843-1845 (frame slot, `nrvo_access_width` 1610-1614), 1821 (by-value slot), 1891 (deref), 1777-1785 (copy source), 1885 (`NRVO_ACC_ALL`). The copy-out read is NOT full: see 8.
3. 1838 + 1846-1847, 1880 + 1888-1889, 1786-1787; `nrvo_frame_cover` 1675-1678 gives `kill` only for `w > 0`.
4. 1841 (`!(o.is_lval || irop_is_llocal(o))`), 1857-1859 (`deref`).
5. 1862-1879 (`nrvo_arg_kind` == 1, index immediate), 1882-1886 (all when unknown). That `unknown` is always set in the other cases rests on `nrvo_uses` 880-885 (`ref |= t; ind |= t` for every deref of a tainted vreg), not on a line here.
6. 1737 and `nrvo_uses` 853-854, 880-884, 926-928 (call gets `ref | val` of its PARAMs). NOTHING in this function.
7. 1755-1759 (args not found: all), 1762-1767 (size not immediate: all if unknown, else nothing), 1771-1795 (kinds 1, 2, 3, other).
8. 1777-1782: only `nrvo_ret.member` bytes. FALSE: the caller can read padding through `unsigned char *` (report).
9. 1802-1809: writes `sret_calls[c]` bytes, returns before the `unknown` test. That no other address reaches such a call: `nrvo_uses` 909-916 (`eh |= val` for any address argument of a call with a result buffer) -- not a line here.
10. 1811-1813.
11. 1819-1822 (slot), 1823-1825 (vreg lvalue).
12. 1868-1876.
13. 1863 (`!postinc` guard) with 1882-1886; 1871-1872 (index not immediate).

**Tried.** (all in `out/`, through `judge`)
- 6: `a.c` (32 functions): R writes then S reads through a by-value struct, a 64-bit member, a narrow member, a TEMP with constant, negative and scaled index, a post-increment pointer, a nocapture callee, memcpy to a local and to a global; S writes after the copy by store, narrow store, memset, memcpy from a global, a result-buffer call. All refused or correct ("same", 98 of 107 lines ran). `b.c`: conditional and loop writes, `goto` loop, `switch`, memcpy with a variable size, a pointer VAR as copy source, a second copy S -> other R bytes ("same" for those, `b1` hit).
- 7: size not immediate (`b4`, line 1764 ran); lines 1757-1758 (arguments not found) and 1791-1794 (argument of kind 0 with `unknown` clear) did not run: no C program reaches them, as every address argument of a memop sets `ind`.
- 9: `t3.c`, `t4.c`: a call with a result buffer in the family that also gets `&s.a`. Not merged: the address argument escapes in `nrvo_uses` (for `t4` through the known numbering bug of `param_nocapture`). No program where such a call is merged.
- 8: `t2.c` (memset of R's padding bytes before the copy: refused, the copy S -> R reads all of S); `b.c`/`b1.c` (store to S's padding byte after the copy): hit.

**Open.**
- The hit is in padding bytes only (unspecified value): the judge counts it, a strict reading of C does not. No member byte was ever wrong.
- 6 has no line in this function; if `nrvo_uses` misses a deref, `nrvo_access` records nothing (1789-1790, 1793, 1826).
- 9 is closed by `nrvo_uses` 909-916 only; the comment at 1805-1807 ("any other is an escape") is not what the code there checks.
- `nrvo_clobbers_live`, `nrvo_succ`, `nrvo_span` (callers and helpers of the liveness walk) were not reviewed.
- 2026-12-04 (Claude Opus 5.5): GLM's b1.c (a later store to a padding byte of the merged local shows in the returned struct) is judged `hit` but not filed: the bytes differ only in the padding of a struct returned by value, which C leaves unspecified (6.2.6.1p6).
- 2026-12-04 (Claude Opus 5.5): fix tried and reverted. Counting every copied byte as read (dropping the `nrvo_ret.member` filter) breaks test_return_try_forwards_into_return_buffer: the Zig `return try f()` error union (160-byte payload + u16, 2 padding bytes) is no longer built in *P0 and copies 160 bytes again. The filter stays by design.

## `nrvo_reroute`

- hash: fd12665eaa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Points a struct-returning call's hidden result pointer at a fresh frame temporary and inserts `memmove(original_dst, &tmp, size)` right after the call.

**Needs.**
1. The memmove goes to the address the destination had when the call was made (the call, a nested function or a store through a pointer must not change it).
2. The snapshot loads (`*x`) or copies (`x`) according to what the operand means.
3. Every path to the PARAM0 instruction runs the snapshot.
4. The copy runs once after each normal return of this call, and not on paths that jump to the following instruction.
5. A recomputed address equals the original one.
6. The temporary has the size and alignment the callee may assume, and overlaps no live slot.
7. `size` is exactly the number of bytes the callee's result occupies in the destination (nothing for an empty struct).
8. The new call id and orig_index values collide with nothing.
9. Operands are not read through stale pointers after the pool or instruction array reallocates.
10. The inserted call is legal where the original call sits (nested inside another call's argument list).

**Checked by.**
1. 1211-1232 (only frame addresses and single-def TEMPs are reused; everything else is snapshotted); single def: `nrvo_temp_def` 157-168.
2. 1219-1221. Tried for pointer params, globals, `**pp`; not proved for every operand form.
3. 1227 (`nrvo_insert_landing`).
4. 1294-1298 (`tcc_ir_insert_instructions_before` moves jump and switch targets past the inserted code).
5. 1245-1248 with the single def of 1244.
6. 1204 for size and 4/8 alignment; NOTHING for a return type aligned above 8.
7. sret_nrvo.c: `tcc_ir_sret_dealias` (`sret_calls[c]`, `sret_calls_empty` skipped).
8. 1258, 1281, 1292, 392.
9. 1202 copies `op`; instructions are re-indexed after each insert (1233); 1224 and 1272 keep indices, not pointers.
10. NOTHING (relies on codegen handling a nested call, as for the original one).

**Tried.** (all "same"; i.c ran 72 of 72 lines)
- 6: c.c, `aligned(16)` return type through a pointer, callee checks `&r & 15`. No difference. -O0 frame slots are only 8-aligned anyway (see nrvo-overaligned-local-loses-alignment.md).
- 10: i.c, reroutes inside a six-argument call and inside another sret call's argument. No difference.
- 1, 2: a.c, b.c: pointer, ternary, switch, loop, goto, global pointer destinations.
- 5: g.c, i.c: `*&s`, `*(&s+0)`, `(&s)[0]` on struct parameters; d.c, p482.c: `s = f(s)`.
- 4: b.c fall-through between switch cases; e.c setjmp/longjmp out of the callee.
- 6, 7: f.c: 3-byte packed struct, 64-bit members, volatile destination.

**Open.**
- Nested functions (static chain, nonlocal goto) not run: the judge's clang rejects them (h.c).
- Operand forms in 1219-1221 (llocal VAR, spilled STACKOFF pointer) were not confirmed from the IR to occur.
- A TU that defines its own `memmove` was not considered (reserved identifier).

## `nrvo_buffer_frame_off`

- hash: a80522c651
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and `*off` = frame offset when a sret call's buffer operand is a frame address, directly or through a chain (<=8) of single-def TEMPs defined by ASSIGN, LEA or ADD #imm; else 0.

**Needs.**
1. every TEMP step has exactly one def before `at` (so the value is that def's)
2. a followed operand is a plain value (not lval, not llocal, a TEMP/VAR vreg)
3. an ADD adds only a non-symbol IMM32, so `add` is the exact byte displacement
4. the result is the address of the same frame object the callee will write (the offset lands in the object the caller then looks up)

**Checked by.**
1. nrvo_temp_def (1178; single def and d < at, 154/166)
2. line 1176 (is_lval, llocal, v<0, tag)
3. line 1184 (tag IMM32, not sym)
4. NOTHING here: the caller (tcc_ir_sret_dealias, 1346) takes `off` into tcc_ir_frame_object_at; an offset one past an object or into a neighbour is UB in the source

**Tried.**  4: p4.c (member buffers `o.m[2] = make()` through ADD chains, address of the very member stored in a global the callee reads while writing; one conditional-index variant): all hosts agree; lines 1175-1192 ran except 1177, 1180, 1189 (no refused step: every chain step was a single-def TEMP by ASSIGN/LEA/ADD #imm).

**Open.**  A def that does not dominate `at` (single def in a branch): no program built. VAR sources return 0, which only reroutes.

## `nrvo_cidx`

- hash: 7fefa0bfa9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a TEMP/VAR vreg to its slot in the carrier table, or -1 when out of range or another type.

**Needs.**  none beyond the types.

**Checked by.**  n/a, trivial.

**Tried.**  nothing needed.

**Open.**  nothing

## `nrvo_cx`

- hash: 55982f130f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Carrier index of a VREG operand or a vreg-backed STACKOFF slot, else -1.

**Needs.**  none beyond the types.

**Checked by.**  n/a, trivial.

**Tried.**  nothing needed.

**Open.**  nothing

## `nrvo_p0_value`

- hash: 7b5f4912e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when operand `o` reads P0 itself, the sret home slot, or a carrier as a value (not dereferenced).

**Needs.**
1. a yes means the operand's value is P0 (or a copy of it): the home slot only as lval with offset func_vc, P0 only as non-lval
2. for a carrier VAR: not llocal, VREG or lval; for a carrier TEMP: not lval

**Checked by.**
1. lines 1462-1466
2. lines 1468-1471 (c->car[x] is computed by the caller as a fixpoint of copies of P0)

**Tried.**  -

**Open.**  The carrier fixpoint's soundness (caller, not in this group) was not reviewed; a program with a VAR carrier reassigned from a non-P0 value was not built.

## `nrvo_succ`

- hash: d89d3a08f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills `out` with the control-flow successors of instruction j (jump target, switch table entries plus fall-through, next instruction), returns the count, or -1 for a computed goto or a bad table.

**Needs.**
1. every way out of j is listed, or -1 (unknown: callers treat it as all)
2. a JUMP/JUMPIF target index is the real target
3. switch default and all entries are listed or -1 is returned when `cap` is too small
4. RETURN* have no successor

**Checked by.**
1. cases 1574-1606; asm goto never reaches it because the pass refuses a function with inline asm (sret_nrvo.c:1008)
2. tcc_ir_op_dest_imm; callers bound `succ[k] < n`
3. 1591-1597
4. 1574-1576

**Tried.**  -

**Open.**  setjmp/longjmp re-entry is not an edge (returns-twice class; the dealias side checks tcc_ir_calls_returns_twice, the merge side was not shown to). Such a program has UB for the changed locals, so none was built. p3.c ran a dense switch state machine and a computed goto through merge: same.

## `nrvo_access_width`

- hash: d091e6e3bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bytes an access of this operand's btype covers; 0 for struct/complex (callers read that as 'to the end of the object, nothing written whole').

**Needs.**  none beyond the types.

**Checked by.**  n/a, trivial.

**Tried.**  nothing needed.

**Open.**  nothing

## `nrvo_span`

- hash: ac1760c2f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the granule layout for bytes [B,E): granule size g = ceil((E-B)/NRVO_SPAN_MAX), ng granules, nw mask words.

**Needs.**
1. ng <= 64*NRVO_SPAN_WORDS so masks fit the mask arrays
2. g >= 1, the last granule may be short

**Checked by.**
1. g is the ceiling of E-B over SPAN_MAX, ng = ceil((E-B)/g) <= SPAN_MAX; 2. line 1632 (max with 1)
caller needs E > B (merge guarantees non-empty S)

**Tried.**  -

**Open.**  p1,g40,g100,g130,g131,g300: g in {1,2,3,5}, short last granule at g130/g131: same.

## `nrvo_mask_set`

- hash: 054f596ea5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets bits [a,b) of a multiword mask.

**Needs.**
1. 0 <= a, b <= 64*words of m
2. the shifts are < 64

**Checked by.**
1. callers pass granule indexes below ng (span_cover clamps lo/hi to [B,E])
2. hi==64 special-cased (1643); lo = i%64 < 64

**Tried.**  -

**Open.**  nothing

## `nrvo_span_cover`

- hash: 62bcc83c70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the granules a byte range [p,p+w) of *P0 touches in `any`, and those it covers whole in `kill`.

**Needs.**
1. any = every granule intersecting the clipped range (superset)
2. kill = only granules fully inside the range; the short last granule counts as covered iff the range reaches E
3. range clipped to [B,E)

**Checked by.**
1. line 1661 (floor/ceil)
2. 1664 (ceil start, floor end, ng at E)
3. 1658

**Tried.**  -

**Open.**  g130/g131 words at both ends (short last granule) plus write-S-read-R and write-R-read-S at several indexes: same. Partial writes to a granule never kill: checked on paper.

## `nrvo_frame_cover`

- hash: 7fe4ae2882
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps frame bytes [off,off+w) of an object in `ov` to *P0 granules; w<=0 means the rest of the object and no kill.

**Needs.**
1. off lies in an object of the family and that object is in `ov`
2. the range stays inside that object (else bytes of a neighbour are missed)
3. w<=0 only reads/touches, never kills

**Checked by.**
1. 1672-1674
2. NOTHING: a w that runs past the object end is clamped only to the span (sp->E), not the object; an access wider than its slot would need UB
3. 1675-1678 (kill NULL when !whole)

**Tried.**  2: not a reachable shape from valid C, no program.

**Open.**  -

## `nrvo_type_cover`

- hash: f1244e16d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks in `cov` the bytes of the returned type occupied by some member (padding stays 0); bitfields cover the bytes their bits span, deep/unknown shapes cover everything.

**Needs.**
1. every byte a member can occupy is marked (a missed byte means a copy-out read is not counted as a read)
2. unions: all members at offset 0
3. bitfield bytes from f->c with BIT_POS relative to f->c
4. arrays: each element recursed; size-0 or depth>=8 falls back to all bytes

**Checked by.**
1. 1721-1722 fallback, 1696-1709 struct
2. members of a union have c=0
3. 1702-1704
4. 1711-1720; depth guard at 1696/1711

**Tried.**  -

**Open.**  p5.c: struct with 12/12-bit and 3/29-bit bitfields next to chars in an array, S writes to each member after the merge copy, and R writes with read-modify-write: same. Padding is not read by valid programs.

## `nrvo_side_put`

- hash: 3016d8ab36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores an access record for instruction j in the side table when it touches any granule.

**Needs.**
1. a record with all-zero masks is skipped, so `at[j]` stays -1 = no access
2. `at` has n+1 entries and the array grows

**Checked by.**
1. 1909-1912
2. 1913-1919 (callers allocate at[] with n+1)

**Tried.**  -

**Open.**  nothing

## `nrvo_clobbers_live`

- hash: a88017b8dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when some instruction of the W side writes a granule that is still to be read, before a whole write kills it, on some path (backward liveness of the R side to a fixpoint).

**Needs.**
1. every CFG edge is present (nrvo_succ), unknown edges mean all live
2. R-side kills only remove granules a whole write covers (kill masks)
3. reads of R in later instructions count even when reached through loops (fixpoint)
4. a write is judged against the live-OUT of its own instruction
5. `succ` buffer big enough for any switch

**Checked by.**
1. nrvo_succ and the -1 case at 1942
2. a->kill computed by nrvo_span_cover
3. 1948-1965 loop until no change
4. 1971-1973
5. 1930-1933

**Tried.**  -

**Open.**  p1 (loops, conditional write, partial copy), g* (G sizes), p3 (dense switch, computed goto): same. Both directions (S writes while R live, R writes while S live) were attacked in g*.

## `nrvo_arg_pos`

- hash: 9cec1235ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives the *P0 byte a copy argument names: 0 for P0, base+off-lo for an address in a family object, else -1.

**Needs.**
1. kind 3 means P0 itself
2. kind 1 only when the offset falls in a listed object
3. the caller treats -1 as 'not a matching copy'

**Checked by.**
1. 1987
2. 1991-1992 via nrvo_obj_of
3. merge_ok: `pd != ps` at 2041 (a -1 on both sides is stopped by `pd < B`)

**Tried.**  -

**Open.**  nothing

## `nrvo_merge`

- hash: 6ccb640ffb
- status: draft
- report: nrvo-overaligned-local-loses-alignment.md, sret-nrvo-merged-objects-compare-equal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows the family by locals that a memcpy/memmove copies whole (or the part-extent of an error union) into its bytes, when nrvo_merge_ok accepts.

**Needs.**
1. the copy goes from a frame object S outside the family to a place inside one family object, constant size, word aligned
2. S is a whole frame object extent, placed at B inside *P0 on 4-byte alignment, inside the buffer
3. S does not overlap the family's frame bytes
4. S's alignment need is satisfied by the buffer
5. no address of either escapes and the lifetimes never meet (nrvo_merge_ok)
6. a candidate budget bounds the work

**Checked by.**
1. 2146-2151
2. 2156-2169
3. 2166-2169
4. NOTHING beyond `buf_align < 4`, `(slo&3)`, `(B&3)`: an over-aligned S is not refused (same class as open report nrvo-overaligned-local-loses-alignment; unobservable without an escaping address, which nrvo_merge_ok refuses)
5. nrvo_merge_ok (2173)
6. 2135-2139

**Tried.**  4: not reproducible without the address escaping, which is refused; no program spent.

**Open.**  The part-copy path is reached (g40/g100/g130/g131/g300/p3/p5, the error-union payload copy: 2158, 2160-2161 ran, same); its refusals 2159 and 2162 and the alignment refusal 2170 were never reached. The error-union shape is also covered by tests/ir_tests/bug_sret_nrvo_partial_forward.c.

## `nrvo_insert_landing`

- hash: 400342e09b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Inserts `q` before `at` and moves every jump, switch entry, label and the is_jump_target flag from `at` onto the new instruction.

**Needs.**  1. `at` is an existing instruction index (< next_instruction_index).
2. tcc_ir_keep_label_ahead moves every kind of entry (JUMP/JUMPIF, switch tables, labels, flag).
3. The inserted `q` has no effect other than defining its own temp (it now runs on every entry).

**Checked by.**  1. all callers pass a live j (sret_nrvo.c: nrvo_insert_addr, line 2501 caller); 2. source/ir/frame.c: tcc_ir_keep_label_ahead (JUMP, JUMPIF, switch default+targets, labels); 3. nrvo_insert_addr builds only ADD/ASSIGN into a fresh temp.

**Tried.**  p3.c, q1.c (6 of 6 lines ran, same). p1.c and p2.c (mk2, computed goto into the result's field writes) are `hit` at -O1/-O2/-Os, but the cause is not this function: `TCC_DISABLE_PASS=sl_forward` alone fixes p2.c, and the IR after sl_forward reads l0's T10 at l1 (known: docs/bugs/sl-forward-computed-goto-label.md). Asm-goto targets are not named by the loop in keep_label_ahead except through labels; not tried.

**Open.**  Asm goto targets that are not in label_pos.

## `nrvo_insert_addr`

- hash: 6454a5d0d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Inserts `t <- P0 [ADD #k]` before `at` so every jump to `at` lands on it, and returns t.

**Needs.**  1. t is a fresh temp defined once.
2. Every entry to `at` runs the address computation (landing).
3. P0 holds the return buffer on every path to `at`.
4. k fits imm32.

**Checked by.**  1. tcc_ir_get_vreg_temp; 2. nrvo_insert_landing; 3. caller nrvo_rewrite (P0 is a parameter vreg, not redefined); 4. int k.

**Tried.**  p3.c and q1.c ran all 11 lines: same (p1.c's hit is the known sl_forward bug, see nrvo_insert_landing).

**Open.**  nothing

## `nrvo_drop_memop`

- hash: e3b695a379
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Removes a copy/fill call at `i` (params nopped), turning a used result into `q <- a0`.

**Needs.**  1. `i` is the call and its params are the ones ir_opt_nop_call_params finds.
2. a0 is still valid at the call (not redefined between the PARAM and the call).
3. The result `q <- a0` has pointer width and is not an lval.
4. The removed callee really only writes the destination.

**Checked by.**  1. caller at sret_nrvo.c:569 passes the located call; 2. PARAMs are adjacent to the call in this IR form (caller); 3. lines 436-438 clear is_lval and set INT32 for a vreg; 4. nrvo_is_memop_callee at the caller's site selection.

**Tried.**  p3.c: memset result read (`q = memset(&r,0,..)`), memcpy removed: 14 of 14 lines ran, same.

**Open.**  a0 that is a symref/imm (btype left as is); not constructed.

## `nrvo_sym_word_aligned`

- hash: a963cfd9a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True if a local symbol in an initialised section with align>=4 sits at a word-aligned address plus addend.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  p1-p3, q1 big() and rework rw1.c (`L r = gL`, `r = gM`, `r = *p`) did not reach the memcpy4 loop (sret_nrvo.c:2386-2415, which takes only calls named __aeabi_memcpy/__aeabi_memmove). Rework 2026-12-10: rw2.c (explicit `__aeabi_memcpy(&r, gtab[+off], N)` into the returned object, NRVO built) judged `same`, 8 of 10 lines; 451 (no symref) and 455 (undefined/external/non-local symbol) did not run.

**Open.**  An external or undefined source symbol (answer 0, safe); a source in a section with align < 4.

## `nrvo_arg_src`

- hash: 7e8f32d01e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the src1 of the single ASSIGN/LEA def of a TEMP argument, else the argument.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Rework 2026-12-10: rw2.c (c2: source `gtab + 2` through a TEMP; c1/c3 direct) judged `same`, 4 of 5 lines; 465 (the argument returned unchanged, no ASSIGN/LEA def) did not run.

**Open.**  An argument whose def is no ASSIGN/LEA (returned unchanged; nrvo_sym_word_aligned then sees no symref and answers 0, safe).

## `nrvo_is_memop_callee`

- hash: 48153629e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for memcpy/memmove/memset/aeabi variants by name.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none (trivial)

**Open.**  nothing

## `nrvo_off_mask`

- hash: aac03ca42a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bit k set for each range containing `off`.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none (trivial)

**Open.**  nothing

## `nrvo_derives`

- hash: d40870d1f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops whose result is computed from address operands (the result is then an address into the same object).

**Needs.**  1. Every op that can carry an address into its result is listed or falls to the escape default.

**Checked by.**  The caller's final `else eh |= val` makes every unlisted op (NOT-like, DIV, MLA, ADC, REV...) an escape: safe.

**Tried.**  none needed

**Open.**  Listed ops with 64-bit or second dests (PACK64, UBFX) not examined.

## `nrvo_inspects`

- hash: e8b1a2930c
- status: draft
- report: sret-nrvo-merged-objects-compare-equal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops that only read values (CMP, TEST_ZERO, jumps, SETIF). Comparing two merged objects' addresses is the open report sret-nrvo-merged-objects-compare-equal.md.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none (trivial)

**Open.**  nothing

## `nrvo_frame_hidden_ex`

- hash: c8384fd182
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the frame can be reached other than through IR operands (asm, nested functions, static chain, label addr unless flow_ok, bounds checking).

**Needs.**  1. Every frame-aliasing construct is listed.

**Checked by.**  1. lines 1008-1016; setjmp is not listed (open report nocapture-pointer-word-ignores-longjmp-edge.md).

**Tried.**  none

**Open.**  Whether builtin_apply covers all `__builtin_*` frame readers.

## `nrvo_frame_hidden`

- hash: e7152e3966
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  nrvo_frame_hidden_ex with flow_ok=0.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none (trivial)

**Open.**  nothing

## `tcc_ir_analyze_param_nocapture`

- hash: 45cbdd1687
- status: draft
- report: nocapture-param-bit-is-vreg-position.md, nocapture-pointer-word-ignores-longjmp-edge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes the nocapture bitmask of a static, non-weak function's parameters and stores it in sym facts.

**Needs.**  1. Bit i is the parameter at argument index i.
2. All uses are visible (no hidden frame access).
3. Every way a captured pointer is read is a CFG edge.

**Checked by.**  1. NOTHING (open report); 2. nrvo_frame_hidden; 3. NOTHING (open report).

**Tried.**  Covered by open reports; ran only 3 of 19 lines in p3 (no param pointers, static)

**Open.**  no program exercised lines 1035-1053.

## `tcc_ir_frame_range_escapes`

- hash: 2fee408069
- status: draft
- report: sret-nrvo-merged-objects-compare-equal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if an address into frame range [lo,hi) escapes or analysis is unsure.

**Needs.**  1. nrvo_uses sees every address use.

**Checked by.**  nrvo_frame_hidden then nrvo_uses.

**Tried.**  q2.c (sret call's result copied into a second local whose address escapes, param_copy_alias path): 6 of 7 lines ran, same.

**Open.**  Line 1059 (hidden frame) not run.

## `nrvo_reach_from`

- hash: 8bc4270aa5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Marks every instruction reachable from marked ones via nrvo_succ; unknown flow marks everything.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  q1 fam() did not reach it (the earlier reroute gave its sret call a fresh buffer). Rework 2026-12-10: rw3.c g1 (`B r = mk(n); keep(&r); ...; return r`: the sret call into the object comes before the escape, so u.esc and u.sret with one object) judged `same`, 22 of 26 lines; g2 (the same in a loop) was rerouted first. Lines 1076-1077 (a switch table widening succ[]) and 1091-1092 (unknown control flow: mark everything) did not run.

**Open.**  The switch-table and unknown-flow paths (lines 1076-1077, 1091-1092): g1's shape with a switch after the escape.

## `nrvo_reach_bits`

- hash: e024d31d28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Per instruction, the set of objects escaped on some path to it (worklist, bits for up to 64 objects).

**Needs.**  1. nrvo_succ lists every successor (switch, ijump=everywhere).
2. n objects <= 64.

**Checked by.**  1. nrvo_succ; 2. caller.

**Tried.**  q1.c (esc: sret call into a local whose address escaped earlier): 29 of 37 lines ran, same.

**Open.**  Lines 1117-1118, 1136-1137, 1143, 1147, 1152-1153 not run.

## `nrvo_refuse`

- hash: ece09cf339
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Prints the refusing line under TCC_NRVO_DBG, frees the cache, returns 0.

**Needs.**  none beyond the types

**Checked by.**  Trivial: the cache is closed on every refusal; nrvo_cache_end is idempotent (guarded by nrvo_cache.ir).

**Tried.**  out/r.c (added at verification: `return *p` on one path) refuses at line 2223 through it: same.

**Open.**  nothing

## `nrvo_is_call`

- hash: 893a02727f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the op has the IR_HZ_CALL property.

**Needs.**  none beyond the types

**Checked by.**  Trivial: the op property table.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_callee`

- hash: 470a5ee14b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name of a library-helper callee, NULL for a unit function or a non-symbol callee.

**Needs.**  none beyond the types

**Checked by.**  Trivial: ir_opt_helper_table_name / ir_opt_sym_is_library_helper handle NULL; NULL only makes callers skip.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_frame_addr`

- hash: 56452f798a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-lval local STACKOFF operand without vreg (an address of a frame slot).

**Needs.**  none beyond the types

**Checked by.**  Trivial: predicate on operand fields; a false answer only refuses.

**Tried.**  nothing needed (no NOTHING). out/a.c (r.a escapes through *pp before the call fill) is judged `irexec` (after sret_nrvo, -O1: memory differs at call fill): output same at every level; with r memset first (or without the *pp store) irexec agrees, so the difference is the indeterminate contents of the escaped uninitialised r (its frame slot vs the caller's buffer), not a miscompile.

**Open.**  nothing

## `nrvo_frame_slot`

- hash: eb367c9695
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for an lval local STACKOFF operand without vreg (a direct access to a frame slot).

**Needs.**  none beyond the types

**Checked by.**  Trivial: predicate on operand fields.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_cache_begin`

- hash: 2c9680e357
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds per-function tables: the single def index of each TEMP (-1 none, -2 several) and empty VAR state.

**Needs.**  1. a TEMP def is any has_dest op, not STORE_INDEXED, with a non-lval dest of that vreg
2. tables sized for every vreg position; larger ones are looked up by scan
3. IR is not modified while the cache is open

**Checked by.**  1. line 123-126, same filter as the scan in nrvo_temp_def (161-164)
2. line 129 and nrvo_temp_def line 151
3. NOTHING by this function: the caller's phases (cache_end before any insert) must keep it

**Tried.**  3: judged d.c, e.c (rewrite after analysis) -- same.

**Open.**  Whether every caller closes the cache before rewriting was not traced past the refusal path.

## `nrvo_cache_end`

- hash: 72932af6ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the tables and zeroes the cache; no-op when not open.

**Needs.**  none beyond the types

**Checked by.**  Trivial: guarded by nrvo_cache.ir.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_temp_def`

- hash: 63d391bfb3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the only def of TEMP v if it precedes `at`, else -1.

**Needs.**  1. v is a TEMP
2. exactly one non-lval def in the function
3. that def is before `at`
4. cached and scanned answers agree

**Checked by.**  1. line 149
2. cache: tdef -2 at 131; scan: 165
3. lines 154 / 165
4. same filters (123-126 against 161-164)

**Tried.**  2,3: programs b.c, c.c, d.c ran both paths (15 of 17 lines) with no difference. A def that does not dominate `at` is not excluded, but a TEMP with one def has no other path value.

**Open.**  Dominance of the single def over `at` not checked by this function.

## `nrvo_var_frame_addr`

- hash: 43dece040f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Cached answer: whether every def of VAR is the same frame address, with the offset.

**Needs.**  1. a VAR met again during its own scan is treated as not an address
2. cache and scan agree
3. the cache is only used for the open ir

**Checked by.**  1. vstate 2 set at line 190 before the scan
2. line 192-200 delegates to the scan
3. line 183

**Tried.**  b.c ran it (4 of 14 lines; 185, 190-195, 198-201 not run): same. 1: NOTHING run; d.c (loop, v = r.a + ..) does not reach this function (its verdict lists it as not run).

**Open.**  A cycle result is cached as 'not an address' for VARs reached from it: only refuses more.

## `nrvo_var_frame_addr_scan`

- hash: 47d22b09f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True with *off when all defs of VAR are ASSIGN/LEA/STORE/ADD-imm of one frame address (directly or via a TEMP).

**Needs.**  1. every write to the VAR is seen as a def with a dest vreg of it (inline asm via ASM_OUTPUT, calls, loads all fail)
2. all defs give the same offset
3. a store THROUGH the VAR (lval dest of that vreg) is not a def of it
4. depth bound stops recursion

**Checked by.**  1. lines 213-217 and the `goto fail` for any other op (227-228)
2. line 236
3. NOTHING: line 216 only skips llocal dests, not lval ones; line 227 even allows STORE
4. line 207

**Tried.**  3: a store through the VAR counts as a def of the same offset or fails, so it can only add a def equal to others or refuse; a VAR with no other def is uninitialised (UB). Only b.c ran it (25 of 40 lines): same; c.c and d.c do not reach it.

**Open.**  No program found where the lval store makes a VAR with real different values look like one address.

## `nrvo_call_args`

- hash: 1d901c59d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fetches args 0..2 of a call; true when all are PARAMs found and arg 2 is an immediate.

**Needs.**  none beyond the types

**Checked by.**  Line 327-329; a false answer only breaks/refuses at the callers.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_obj_of`

- hash: 3feae56f17
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the object containing frame offset off, or -1.

**Needs.**  none beyond the types

**Checked by.**  Trivial lookup over [lo, lo+size).

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_operand`

- hash: 0a070f5fe9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads operand k (dest, src1, src2, accum) of q, returning 0 when the op lacks it.

**Needs.**  none beyond the types

**Checked by.**  Trivial: has_* flags and tcc_ir_op_is_mac.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `nrvo_set_operand`

- hash: da579af50d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Writes operand k of q back (dest, src1, src2, accum).

**Needs.**  1. k names an operand the op has (the setters ignore a missing one, accum checks the pool)
2. the pool slot is not shared with another instruction

**Checked by.**  1. callers take k from nrvo_operand (success); the setters re-test has_*
2. NOTHING here: pool slots are per instruction (tcc_ir_pool_add)

**Tried.**  2: e.c ran the rewrite (4 of 9 lines) with correct output.

**Open.**  Pool-slot sharing after copies by earlier passes not examined.

## `nrvo_insert`

- hash: 61f0807091
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Gives q a fresh orig_index and inserts it before `at`.

**Needs.**  1. orig_index unique
2. indices after `at` shift: callers re-find q

**Checked by.**  1. line 392
2. callers (j += 2 after insertion, line 2514)

**Tried.**  e.c ran insert (4 of 4 lines) correct.

**Open.**  Jump-target handling is nrvo_insert_landing's, outside this group.

## `nrvo_merge_ok`

- hash: f9e2ba62f0
- status: draft
- report: sret-nrvo-merged-objects-compare-equal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Answers whether local S, copied whole into bytes [B, B+size) of *P0 by memcpy/memmove, can share those bytes with the family of objects already built in *P0: no address of S or the family escapes, and on no path is a write to one side made while the other side's value is still to be read (S->R / R->S copies at matching bytes count as no-ops).

**Needs.**
1. No address of S or of any family object escapes (no call, store, compare or asm sees it): `!u.bad && !u.esc`.
2. The copies treated as no-ops (idc) copy the same *P0 bytes at both ends, inside S, and inside one family object on the other end.
3. Every other instruction that touches S's or an overlapping family object's bytes is placed on the right bytes (frame slots, `&obj+k` loads/stores, memop helpers, sret result buffers, struct-by-value params); an access through an unknown address is taken as touching all of them.
4. No instruction touches both S and R at once (other than the idc copies).
5. S is never written where R's value is still to be read (live) on some path, and R never where S's is: CFG liveness with every successor (JUMPIF, SWITCH_TABLE, IJUMP, returns).
6. Writes that cover a granule whole are the only kills; granules round the right way (any rounds out, kill rounds in).
7. Only the bytes of the return type's members count as read by the copy-out to P0.
8. Addresses of two merged objects are never compared (relative visibility).

**Checked by.**
1. 2013 (nrvo_uses results); the address-compare part of it is NOTHING, see 8.
2. 2041, 2045-2050, 2052.
3. 2095-2096 via nrvo_access (1735-1892); I did not audit nrvo_uses, which fills u->ref / u->ind.
4. 2101-2106.
5. 2108-2111, nrvo_clobbers_live 1925-1979 (successors 1567-1607).
6. 1656-1665 (nrvo_span_cover).
7. 1777-1783.
8. NOTHING (open report sret-nrvo-merged-objects-compare-equal.md).

**Tried.**
- 8: not tried (open report).
- Merge of S into a member of a bigger R, with S or R written / read after the copy, in a branch, in loops, in a switch, with a goto loop: out/a1.c, ba1-3.c, d1.c, e1.c, h1.c — ba1-3, d1, h1 same (86-88 of 94 lines); the merge was refused (lifetimes meet or touches both) or taken correctly where S was dead. Verifier re-run: a1.c (and a2.c, a3.c) missed, the function did not run for them; e1.c unclean (the hosts disagree: g6 with m == 0 reads big.in uninitialised, the program's own UB), so it proves nothing.
- Pointer / dynamic index access to S and R (p++ loops, s.q[m], big.in.q[m], p = m ? &s : &big.in): out/c1.c, c2.c — same, all refused.
- Partial copy (S bigger than the copied part, S.a overlaying a live R member): d1.c — same, refused.
- Whole-struct S merged at B=0 with `return s` as a second copy out; R->S and S->R copies, loops: f1.c — same.
- Two-level family (S into Mid into Big), sret calls into S/R: g1.c — same.
- The programs mostly refused the merge; accepted merges are few (g1 in e1.c, which is unclean, and f1.c h2), so the accept path is lightly attacked.

**Open.**  nrvo_uses (escape and ind/ref sets) not reviewed; the granule path (span > NRVO_SPAN_MAX, g > 1) not run; switch tables with more than 64 entries and IJUMP (-1 successor) not run; lines 2015, 2037, 2051, 2059, 2104, 2113 never ran. Weak: few merges were actually accepted, so the code hardly ran on its success side.

## `nrvo_arg_kind`

- hash: 28ac72b0b6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Classifies call argument `o` at instruction `at` as a fixed frame address (`1`, setting `*off`), symbol address (`2`), `p0` or a copy of `p0` (`3`), or unknown (`0`).

**Needs.**
1. Returning `1` requires `o` to evaluate to `&frame + *off` on every path reaching `at`, not a dereference (`*var`) or `&var` (`TCCIR_OP_LEA` of a `VAR`) or an address-taken/redefined `VAR`.
2. Returning `2` requires `o` to be a non-lvalue symbol address (`SYMREF`, `!is_lval`), or a single-def `TEMP` `ASSIGN`/`LEA` of one.
3. Returning `3` requires `o` to evaluate to `p0` (not `p0 + k` via `ADD`, not `&p0` via `TCCIR_OP_LEA`, not modified via `ASM_OUTPUT` or pointer store).
4. `nrvo_temp_def` only returns a `TEMP` defined once in the function and before `at`.
5. `ADD` chains only follow single-def `TEMP`s with plain non-symbol `IMM32` offsets.

**Checked by.**
1. Lines 253, 271-285, 289, 299; `nrvo_var_frame_addr_scan` (`sret_nrvo.c:204-249`) — NOTHING checks `!(tag == IROP_TAG_VREG && o.is_lval)` at lines 261/299, NOTHING distinguishes `q->op == TCCIR_OP_LEA` from `ASSIGN` at line 324 when `s` is a `VAR`, and `nrvo_var_frame_addr_scan` does not reject an address-taken `VAR` (`addrtaken`).
2. Lines 258, 294.
3. Lines 265, 297, 303-319 — NOTHING checks `q->op == TCCIR_OP_ASSIGN` at line 324 before matching `sv == p0` (`LEA T, P0` gives `&P0`), and lines 346-354 do not check `vq->op == TCCIR_OP_ASSIGN || vq->op == TCCIR_OP_STORE` (an `ADD sv, p0, #4` has `has_dest && has_src1` and `src1 == p0`) or ops without `has_src1` (`ASM_OUTPUT`).
4. `nrvo_temp_def` (`sret_nrvo.c:147-170`).
5. Lines 276, 314.

**Tried.**
- `out/t06_nrvo_arg_kind.c`, `out/t07_nrvo_lower_fills.c` (33/57 lines), `out/t31_nrvo_fills_fields.c`, `out/t33_nrvo_fills_96.c`: `same` at all levels; C pointer locals (`struct Big *p`) were loaded via `TEMP`s or emitted `addrtaken` / escaped in `tcc_ir_opt_sret_nrvo` before `nrvo_arg_kind` could misclassify them, and user C cannot directly construct `ADD sv, p0, #4` on hidden `P0`.

**Open.**
`nrvo_arg_kind`'s missing `LEA`-vs-`ASSIGN` check on `VAR`/`P0` (line 324), `*VAR` `is_lval` check (lines 261, 299), and `vq->op` check in lines 346-354 are latent bugs if an optimization pass leaves `ADD sv, p0, #4`, `LEA T, V_var`, or `IROP_TAG_VREG` `is_lval` `VAR` operands in `FUNCPARAMVAL`.

## `nrvo_lower_fills`

- hash: e3fc4c97da
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Replaces a zero `memset`/`__aeabi_memset` of a non-escaping NRVO object in `obj[0..nobj)` with word `STORE #0`s at the fill's first `FUNCPARAMVAL` for every 4-byte word not overwritten by the straight run of `STORE`s and copies immediately following it.

**Needs.**
1. The fill writes constant byte 0 (`val == 0`), `off` and `n` are multiples of 4 with `0 < n <= 256`, and `[off, off + n)` lies inside a single `obj[ob]`.
2. Every instruction in `[i + 1, break)` runs unconditionally whenever the fill runs (no branch/join skips part of the run), and writes to `cov[]` do not read from `[off, off + n)` beforehand.
3. Uncovered words `[off + w, off + w + 4)` are zeroed before `i` (`pfirst`), without interfering with instructions between `pfirst` and `i` or jumping past the inserted stores.
4. `nrvo_drop_memop` preserves any used return value of `memset` (`q = memset(a[0], ...)` becomes `q <- a[0]`).
5. `i` and `site` stay synchronized when multiple stores (`ins > 1`) are inserted at `pfirst`.

**Checked by.**
1. Lines 485-502 (`sz` and `val == 0` are `IMM32`, `nrvo_arg_kind == 1`, `ob >= 0`, `!(off & 3)`, `!(n & 3)`, `n <= 256`, `off + n <= obj[ob].lo + obj[ob].size`).
2. Lines 505-547 break on anything except `NOP`, `FUNCPARAM*`, address `ASSIGN`/`LEA` to `TEMP`, `STORE` to frame slot with `!v.is_lval`, or `memcpy`/`memmove` from a symbol or frame object outside `obj`.
3. Lines 549-567 insert `STORE #0` using `nrvo_insert_landing` — NOTHING updates `i` inside the `w` loop (`ir_opt_get_call_param_index(ir, i, k)` at line 560 returns `-1` for `ins >= 1`, inserting later stores at `i` instead of `pfirst`, though still before `call`), and NOTHING checks that no store to `obj` sits between `pfirst` and `i` (e.g., side effects in later arguments of `memset`).
4. `nrvo_drop_memop` (`sret_nrvo.c:426-443`).
5. Lines 568-571 (`call = i + ins`, `shift += ins`, `site += ins`).

**Tried.**
- `out/t07_nrvo_lower_fills.c` (52/78 lines, including `p = memset(&r, (r.a[0] = 99, 0), sizeof(r))` and 32-byte multi-word fill), `out/t31_nrvo_fills_fields.c`, `out/t33_nrvo_fills_96.c`: `same`; TCC's frontend evaluates `arg 1` before emitting `FUNCPARAMVAL 0`, so `r.a[0] = 99` landed before `pfirst`.

**Open.**
Lines 520-544 (`cov[]` marking from `STORE` and `memcpy`) were not reached because `mem_inline` or `STORE_INDEXED` preceded or broke the run; the stale `i` in `ir_opt_get_call_param_index(ir, i, k)` for `ins >= 1` is harmless as long as `pfirst..i` contains only `FUNCPARAMVAL`s.

## `tcc_ir_sret_dealias`

- hash: 4006008602
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Reroutes every struct-returning call onto a fresh stack temporary via `nrvo_reroute` unless its `PARAM 0` resolves to a word-aligned local frame object `[lo, hi)` whose address does not escape along any path reaching the call (in a function without hidden frame accesses or `returns_twice` calls).

**Needs.**
1. Empty-struct `sret` calls (`sret_calls_empty[c]`) are skipped so no out-of-bounds copy is emitted.
2. Buffer kept in place only if `o` resolves to a word-aligned fixed frame object `[lo, hi)` (`!(off & 3)`).
3. No hidden frame access (inline asm, nested function/static chain, bounds checking) or `returns_twice` call exists in the function (`all == 1` reroutes all).
4. If any address into `[lo, hi)` escapes at instruction `j` (stored to memory, passed to a non-memop call, or returned), and `j` can reach `call` via CFG edges (`nrvo_reach_bits`), the call must be rerouted.
5. `nrvo_reroute` preserves the original destination address across the call (recomputing frame-slot `LEA` or saving non-stable addresses before `p0i`) and copies the temp result only on the call's fall-through path.

**Checked by.**
1. Lines 1336-1337.
2. Line 1346 (`nrvo_buffer_frame_off`, `!(off & 3)`, `tcc_ir_frame_object_at`).
3. Line 1374 (`nrvo_frame_hidden_ex(ir, 1) || tcc_ir_calls_returns_twice(ir)` — inherits `returns-twice-attribute-ignored-name-list.md` for custom `returns_twice` names, and `nrvo-overaligned-local-loses-alignment.md` is on callee `tcc_ir_opt_sret_nrvo`).
4. Lines 1375-1391 (`nrvo_uses` with `u.borrow_calls = 0` + `nrvo_reach_bits`; `u.bad` reroutes).
5. `nrvo_reroute` (`sret_nrvo.c:1200-1300`).

**Tried.**
- `out/t22_dealias_reroute.c` (67/76 lines), `out/t29_sret_dealias_loop.c` (66/76 lines), `out/t04_sra_expand_whole.c`, `out/t21_sra_whole_all.c`: `same` at all levels; covered in-place retention, aliasing-call rerouting (`a = make_s3_from_ptr()`, `b = make_s3_self(&b)`), ternary non-stable `*p = make_s3_self(p)`, unaligned packed destination, `setjmp`/`longjmp`, loop back-edge escape after call, and by-value self-argument `s = make_s3_byval(s)`.

**Open.**
Nothing beyond the existing open reports (`returns-twice-attribute-ignored-name-list.md` on `tcc_ir_calls_returns_twice` and `nrvo-overaligned-local-loses-alignment.md` on callee NRVO).

## `nrvo_p0_only_copies`

- hash: 4b64ce3ba5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `p0`, its home slot `func_vc`, and any `TEMP`/`VAR` carriers copied from them are read only as the destination (`PARAM 0`) of the return-copy calls `sites[0..nsites-1]`.

**Needs.**
1. Carrier propagation marks all `TEMP`s/`VAR`s receiving `p0`, `home`, or a carrier via `ASSIGN`/`LOAD`/`STORE` (`round < 16`, unpropagated chains fail the check loop).
2. Every operand of every non-NOP instruction touching `p0`, `home`, or a carrier is verified: `k == 0` is only the `home` store of `p0` or a value definition of a marked carrier (`!is_lval`/`!llocal`).
3. Every read (`k >= 1`) of `p0`, `home`, or a carrier is either `site_param[s]` (`k == 1`) or an `ASSIGN`/`LOAD`/`STORE` into a marked carrier (or `home` store of `p0`).
4. Dereferencing a `VAR` carrier (`IROP_TAG_VREG` with `is_lval == 1`) must NOT count as reading `p0`'s value or defining a `VAR` carrier.

**Checked by.**
1. Lines 1485-1500 (`round < 16`), verified by lines 1502-1560.
2. Lines 1521-1534 (`home` store check at 1524-1527; carrier def check at 1530-1532 — NOTHING checks `!o.is_lval` when `o` is `IROP_TAG_VREG` of `TCCIR_VREG_TYPE_VAR` at line 1532).
3. Lines 1535-1559 (`is_site_param` at 1537, carrier-to-carrier/home at 1539-1554, else `ok = 0`).
4. `nrvo_p0_value` (`sret_nrvo.c:1460-1472`) — NOTHING checks `!o.is_lval` when `irop_get_tag(o) == IROP_TAG_VREG` for `TCCIR_VREG_TYPE_VAR` (only `!irop_is_llocal(o)`).

**Tried.**
- `out/t07_nrvo_lower_fills.c` (63/67 lines), `out/t27_nrvo_p0_copies_edge.c`, `out/t31_nrvo_fills_fields.c`, `out/t33_nrvo_fills_96.c`: `same` at all levels; frontend represents `VAR` pointer dereferences using `llocal` or loads through a `TEMP`, so `IROP_TAG_VREG` with `is_lval && !llocal` was not produced on `P0` carriers.

**Open.**
Missing `!o.is_lval` for `IROP_TAG_VREG` `VAR` operands in `nrvo_p0_value` (`sret_nrvo.c:1470`) and line 1532 is latent on raw IR.
