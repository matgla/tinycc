# source/ir/bounds.c

## `ab_find_loops`

- hash: 5f031b09b6
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  Builds the natural-loop forest of the function's CFG for the -Warray-bounds=2 / -Wuse-after-free analysis (bounds.c): one loop per header (all its back edges merged), its block bitset and RPO body list, its parent and each block's innermost loop, and the RPO item lists of every loop and of the function top level; returns -1 (the whole analysis is skipped) when the CFG is irreducible or has more than AB_MAX_LOOPS loops.

**Needs.**
1. The RPO numbers are those of a DFS, so "rpo_number(target) <= r" picks exactly the retreating edges; the dominator tree (tin/tout) belongs to the same CFG.
2. Every retreating edge whose target does not dominate its source makes the function fail (irreducible); no such edge is taken for a back edge.
3. The body of header h is h plus every reachable block that reaches some latch of h without passing h; the latches of one header are merged into one loop.
4. At most one loop per header, at most AB_MAX_LOOPS; `bits`/`loops` are grown before use and are zeroed for the new loop; the failure exit leaves nothing the caller's cleanup trips over.
5. Nesting: sorted by body size, bigger first, `parent` is the innermost loop that contains the header and `inner[b]` the innermost loop of b. This needs two loops of different headers to be nested or disjoint, never equal in size when nested.
6. Item lists: every reachable block is in exactly one list (the top list, or the list of its innermost loop; a header is in its own loop's list, first, and in the parent's), in RPO, and a loop's list never exceeds its nbody.
7. Unreachable blocks are in no loop, no list, no `top`.
8. The CFG has every edge the program can take: no computed goto, setjmp, switch table or asm goto reaches this function.
9. The array sizes (nb ints, nloops bit rows, `order`, `top`) are enough, and nb > 0.

**Checked by.**
1. cfg.c: tcc_ir_cfg_compute_rpo (explicit-stack DFS from block 0) called from tcc_ir_cfg_compute_dominators; bounds.c:2028 calls it, bounds.c:1622 uses rpo_number.
2. bounds.c:1624-1625 (dominates test on every edge with rpo_number <= r, h == u included); cfg.c: tcc_ir_cfg_dominates.
3. bounds.c:1636 (header bit set first, so the reverse walk stops at it), 1641-1657 (reverse walk from every latch, unreachable preds skipped at 1652), 1626 (same loop for the next latch).
4. bounds.c:1626-1637 (head_loop, AB_MAX_LOOPS at 1628-1629, realloc and memset of the new row); 1706-1708 (fail frees `stack`; the caller's `out:` frees what exists, bodies and items are NULL from the memset at 1633).
5. bounds.c:1671-1676 (insertion sort, descending nbody), 1677-1683 (parent from inner[head] before the loop's own blocks are written). Equal size of nested loops cannot happen: the outer one also holds its own header, which the inner one lacks (a reducible-CFG fact from 2).
6. bounds.c:1689-1703 (one case per block; header at 1693-1698; capacity argued by counting distinct blocks of the body, no line tests it). Order: iteration over rpo_order. Walker's need that an inner loop's exits come after its header in the list: argued from "a forward edge goes to a larger RPO number", no line.
7. bounds.c:1652 (rpo_number < 0 skipped), 1666-1668 and 1689-1691 (only rpo_order is iterated).
8. bounds.c:2004-2006 (IJUMP, SETJMP, NL_SETJMP, SWITCH_TABLE, asm goto with a first target make the function skipped).
9. bounds.c:2024 (nb <= AB_MAX_BLOCKS 8192), 1609-1613, 1661, 1665, 1686-1688; nb > 0 because ab_check returns at `if (!n)`.

**Tried.**
The pass only prints warnings, runs on the raw IR before every optimisation, and the judge compares program output, so the judge can never say "hit" for this function; verdicts are only "same"/"missed" with the line coverage, and I looked at the warnings with armv8m-tcc -Warray-bounds=2 myself. No NOTHING in Checked by, so nothing needs to be listed here, but what was run:
- out/p1.c nested loops with `goto next` from the inner loop, a loop with two `continue` latches (same, 72 of 77 lines).
- out/p2.c a goto into the middle of a loop (irreducible; line 1625 fail ran; no warning, as documented) and a loop whose header is block 0 (same).
- out/p3.c 513 sequential loops: AB_MAX_LOOPS fail (line 1629) ran; with an out-of-bounds subscript the function says nothing (silent, as the header comment says for "irreducible", but the "caps" paragraph promises "what it proved so far"); out/p4.c 512 loops, no fail.
- out/p5.c, p6.c 500 and 511 nested loops: no crash, 0.03 s.
- out/p7.c sibling loops of equal size, a loop at the entry block containing an inner loop, a one-block self loop; out/p8.c two do-whiles sharing one header (merged into one loop), dead code after `break` in a loop (same, coverage 69-72 of 77).
- out/t1-t5.c by hand with warnings: multi-latch, nested with break and `goto` out of two loops, continue to the outer loop, a goto into a loop, siblings after and before an inner loop, loops exited with `break` followed by a subscript on the exit value. Every warning printed was a real out-of-bounds access; the missed ones (e.g. t3 g(): a[4] only when n == 3) are paths under an unknown test, which the pass does not report by design.
Union of coverage: every line of the function ran (1625 and 1706-1708 in p2, 1629 in p3, the rest in p1/p4/p7).

**Open.**
- Weak: nothing can be proved wrong at tcc -O1/-O2/-Os by this function, because its result never changes the code, only warnings. A wrong loop forest would show as a wrong or missing warning, which the judge does not see; I checked about 25 warnings by hand, not a systematic false-positive search.
- Condition 6 (items capacity and the exit-after-header order) and 5 (nested or disjoint) rest on the reducibility theorem and on counting, not on a line; no program found to break them. The only way to break them would be a CFG that is wrong (a missing edge); the CFG construction and the callers' skip list (bounds.c:2004) were read only for the ops that can leave a block (cfg.c:63-135), not for every noreturn case of tcc_ir_cfg_instr_ends_flow.
- Behaviour with 513 loops is a silent skip; the file's header comment suggests partial results (not a defect of this function's logic, a doc mismatch).
- Not reviewed: how ab_walk/ab_loop/ab_edge use the forest beyond the lines quoted above.

## `ab_copy_of`

- hash: ca9c336166
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the VAR/PARAM vreg that temp t copies (ASSIGN/LOAD within the last 16 instructions of the block) at instruction `at`, or -1.

**Needs.**
1. t is a temp and its nearest earlier def in the block (within 16) is an ASSIGN or LOAD.
2. The source is a non-temp vreg value (not memory through it).
3. The source vreg is not redefined between the copy and `at`.
4. No write to the source behind the IR (address taken / call / asm) in between.

**Checked by.**
1. lines 405, 407, 413-416 (nearest def going back; any other op gives -1).
2. lines 417-419 (ab_value_vreg, temp rejected).
3. lines 420-429 (scan of every dest between).
4. NOTHING here: a vreg variable has no taken address by construction (address-taken variables live in the frame; ab_lea only follows VAR vregs) - not verified in this file.

**Tried.**  4: p1.c (param p with `&p`, `t = p; *q = 0; if (t >= 4) a[p]`), p4.c (loop with copy `t = i; i = i + 1`, compare on t): judge "same", no false or missing warning; p1 never reached the scan (lines 407-427 not run), p4 only partly (417-427 not run).

**Open.**  The scan lines 417-432 were barely executed by my programs; the 16-instruction window and the address-taken case are untested.

## `ab_cond`

- hash: b80174f6e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the CMP/TEST_ZERO immediately before a block's final JUMPIF and its condition (true on the taken edge), or -1.

**Needs.**
1. The last instruction is a JUMPIF and the compare is directly before it (no other flag writer between).
2. The compare is not inside an inline/skipped range (c->inl).
3. The condition is one of the ten integer conditions.
4. The compared operands are integers of at most 32 bits.

**Checked by.**
1. lines 442, 445 (adjacent instruction).
2. line 442.
3. lines 448-455.
4. line 456.

**Tried.**  Reached in p1-p5 (lines 444-458 run in p1, p3, p4); no difference.

**Open.**  Lines 446, 453-454, 457 (rejection paths) not run; they only return -1 (safe). Whether a hidden entry into the block's last instruction (computed goto) matters is decided by the caller, not here.

## `ab_related`

- hash: 7c9cc993c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when v is a followed vreg or one marked as computed from a followed vreg in `rel`.

**Needs.**
1. v < 0 gives no; the position is below mapn[t] before indexing rel.
2. Over-approximation is only used to decide what to follow, so "yes" too often is safe.

**Checked by.**
1. lines 467, 471-472.
2. caller (ab_follow loop, bounds.c:525-542) uses it only to choose which compares to track.

**Tried.**  p1-p5 run it (all but line 470 in some).

**Open.**  nothing found.

## `ab_fit`

- hash: 616a0189cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Narrows a 64-bit range to an int32 interval, TOP when it does not fit or is empty.

**Needs.**  none beyond the types (inputs computed in int64 by callers: ADD, SUB, MUL, SHL products of int32 fit).

**Checked by.**  line 559.

**Tried.**  Reached by p2, p3, p4, p5 (ADD/SUB); line 561 ran in p3 and p4, not in p2/p5 (judge counts).

**Open.**  nothing.

## `ab_val`

- hash: d524a91d96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The interval an operand holds in state st: an immediate as a point (truncated to int32), a followed vreg's slot, else TOP.

**Needs.**
1. Non-integer or wide operands give TOP.
2. An lval immediate (memory read) is not taken as a constant.
3. The slot value is for the vreg's value, not for memory through it.
4. Unsigned values above INT32_MAX are held as negative int32 numbers; the interval users must know that.

**Checked by.**
1. line 567.
2. line 569.
3. ab_value_vreg (line 370-373) via line 574.
4. NOTHING here: the representation is signed only; callers (ab_xfer, compare refinement) own the unsigned interpretation.

**Tried.**  4: p4.c `h` (unsigned n > 0x7fffffff, index computed from it) and p2.c `h`: judge "same" (no false warning).

**Open.**  Unsigned > INT32_MAX in a pointer-index position not explored beyond these.

## `ab_const`

- hash: d95a5759ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether an interval is a single value and gives it.

**Needs.**  none beyond the types.

**Checked by.**  line 581.

**Tried.**  Reached by p2, p3, p5 through SHL/DIV callers.

**Open.**  nothing. (A same-named static in frontend/gen/builtin/objsize.c is another function.)

## `ab_type_range`

- hash: f8087b3858
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The value range of an 8- or 16-bit operand type from its signedness, TOP otherwise.

**Needs.**
1. The destination's btype/is_unsigned reflect the stored type (the value is truncated to it).

**Checked by.**
1. the caller (line 1061-1063) clamps the result to this range; the operand flags come from the front end.

**Tried.**  p3.c `g` (unsigned short / signed char narrowing, then guards): all lines ran, no difference.

**Open.**  nothing.

## `ab_smear`

- hash: 1b19234434
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Smallest 2^k - 1 that is >= v (0 for v <= 0); the upper bound of an OR/XOR of non-negative values.

**Needs.**  Argument at most INT32_MAX so the loop ends and m does not overflow int64 (guaranteed: int32 interval bounds).

**Checked by.**  caller line 976 rejects negative lows; the bound is an int32.

**Tried.**  not reached by any of Sonnet's programs. (Opus verification, 2026-12-08) p6.c (`(n & 3) | (m & 1)` into int[4], `(n & 3) ^ (m & 4)` into int[8], -Warray-bounds=2): same, no false warning; all 5 lines ran.

**Open.**  OR/XOR with a lo < 0 is rejected, so no other input.

## `ab_width`

- hash: 0abf6bb351
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The byte width of an access type (1, 2, 4, 8), 0 for anything else.

**Needs.**  none beyond the types (0 means not followed; safe).

**Checked by.**  switch 611-625.

**Tried.**  p1-p5.

**Open.**  nothing.

## `ab_obj_ref`

- hash: 6e2bf80831
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 + the index of the (kind, idx, sym) object ref in the table, creating it; -1 when 256 are used.

**Needs.**
1. The same object always gets the same ref; different objects different refs.
2. The array has room for the new entry.
3. A full table gives -1, meaning "no named object" (safe).

**Checked by.**
1. lines 632-634 (key is kind, idx, sym; frame callers use the same idx in ab_object (n == 1) and ab_lea).
2. line 637-638: grows at 0 (to 4), 1 (to 2), 2 (to 4), 4 (to 8)...; capacity is always > nobjs when writing. The 1 -> 2 step is a shrink from 4 but still fits.
3. line 635.

**Tried.**  p2/p5 (globals, frame objects). The 256 limit not run. Two symbols aliasing one object get two refs (alias-symbol class): pointer-difference diagnostics across them are UB in C, so no valid program is affected.

**Open.**  The 256-entry fallback.

## `ab_ptr`

- hash: 2f25696444
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the interval value of a pointer `off` bytes into object obj, with the remaining-size range [slo - off, shi - off].

**Needs.**
1. An offset outside int32 gives a TOP-offset pointer, keeping obj.
2. The remaining range does not overflow int32.
3. Sizes are known (slo >= 0, shi >= slo).

**Checked by.**
1. line 650-651.
2. line 653.
3. line 653.

**Tried.**  p2, p5: line 651 not run. Off outside int32 needs a global with a huge addend; not feasible on a 32-bit target.

**Open.**  nothing. (An off larger than the size gives a negative remaining range, which is the warning's input.)

## `ab_has_flex`

- hash: 1711441bc8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a struct's last member is an array of at most 1 element (flexible, zero-length or [1]).

**Needs.**
1. Every struct for which an initializer or the linker may give more bytes than its size is recognised (a missing "yes" gives a false warning).

**Checked by.**
1. lines 663-667 (last member array with ref->c <= 1).

**Tried.**  p5.c: `struct S { int n; int d[]; }` with an 5-element initializer, `struct Z {int d[0];}`: no false warning. Not tried: a flexible-array struct nested as the last member of another struct or union (GNU extension), a typedef'd or anonymous-struct last member.

**Open.**  Nested last-member flexible struct; a trailing `[2]`..`[N]` struct hack is not valid C and not covered.

## `ab_object`

- hash: b054c0bce3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If op names a frame object or a global (with its addend), returns a pointer interval to it with the object's size; frame slots shared by scopes give the hull and no named object.

**Needs.**
1. The frame object table covers the stack offset exactly, and objects that overlap are merged (hull, unnamed).
2. A global's type size is its real size: not a function, not flexible, not incomplete, not an extern scalar.
3. The addend is added to the global pointer.
4. Complex operands and params are excluded.

**Checked by.**
1. lines 682-698.
2. lines 707-712.
3. line 713.
4. lines 676, 678.

**Tried.**  p2, p5 (globals, struct with flexible array, 2-D array pointer arithmetic), p3 (scoped locals sharing slots): no difference. Not tried: alias-attributed globals of a different size than the target, block-scope `extern` redeclarations with other bounds.

**Open.**  Sizes through `__attribute__((alias))` and weak declarations.

## `ab_addr`

- hash: 63ce091307
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Like ab_object, but only for an operand that is an address (not an lval).

**Needs.**  none beyond the types.

**Checked by.**  line 722 (!is_lval).

**Tried.**  p1-p5.

**Open.**  nothing.

## `ab_lea`

- hash: 53fcfe2862
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The pointer value of `&x` (LEA): an object via ab_object, a frame scalar with its object size, or an unnamed pointer to a w-byte scalar.

**Needs.**
1. For a vreg operand, it is a VAR and a scalar of known width; otherwise no value.
2. When the var has a frame object entry its size is used, else the access width.
3. The access btype is the variable's own.

**Checked by.**
1. line 734.
2. lines 736-743.
3. NOTHING: the btype of the LEA operand is assumed to be the variable's type.

**Tried.**  3: p1, p2 (`int *p = &x; *p = 5`), no difference; p3 did not run it.

**Open.**  A variable viewed with a different btype in the LEA operand.

## `tcc_ir_ab_active`

- hash: 978c78494c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  true when -Warray-bounds=2 is on (level>=2, flag or snapshot, not -w).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `tcc_ir_ab_begin`

- hash: ceb5bf11f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  sets ab_on/ab_uaf and zeroes the four record counts of a function.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `tcc_ir_ab_free`

- hash: bfd2eb1402
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  frees the four record arrays and zeroes pointers and counts.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `tcc_ir_ab_add_local`

- hash: 8b79fa6e04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  records a local/param (offset, size, vreg, name token, line, gcc-style type string) as an object the checks can name.

**Needs.**  1. size>0, no VLA, table not full
2. a stack parameter is skipped
3. with only -Wuse-after-free, only pointer vregs are kept
4. the type string fits o->type (48)

**Checked by.**  1. lines 128-129.
2. lines 131-132.
3. lines 134-135.
4. type_to_str takes the buffer size; memmove at 150 shifts within the string.

**Tried.**  t1/t3 ran the function (20 of 24 lines) with no wrong warning.

**Open.**  long type names are truncated (message only).

## `tcc_ir_ab_said`

- hash: 77c4ed683a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  records (line, idx) the frontend loop pattern already reported, capped at AB_MAX_SITES.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  t5.c (added by the verifier) f: `for (i = 0; i <= 4; i++) a[i]` warns once (level-1 pattern, then said): 7 of 8 lines ran (not 157, full table); same.

**Open.**  nothing

## `tcc_ir_ab_site`

- hash: 0345b71ab3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  appends a subscript site (start = next IR index, index vreg, element count, line, type) and returns its id, or -1.

**Needs.**  1. sites of rolled-back IR are dropped
2. table bounded
3. the id stays valid until its mid/end calls

**Checked by.**  1. lines 169-170 (end > start).
2. line 171.
3. unary.c: only indir() and skip(']') run between begin, mid and end, so no other site is created and no rollback happens in between.

**Tried.**  t1-t4 reach it; lines 170-172 (rollback, full table) never ran. A folded-call rollback was only read, not run.

**Open.**  whether rolled-back sites that are not followed by a new site call stay stale (ab_site_valid, other function).

## `tcc_ir_ab_site_mid`

- hash: 2d9b19fd9f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  sets the site's end to the next IR index when the id is still valid.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `tcc_ir_ab_site_end`

- hash: 4d8c1fae1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  sets one_past/done on a valid site id.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `tcc_ir_ab_inline_mark`

- hash: 1b673897e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  opens an [begin,end) IR range of an inlined body, or closes the last one.

**Needs.**  1. begin/end pair up, so the last range is the open one
2. no nesting (an inner end would close the outer)

**Checked by.**  1. call.c 3168/3245 and cleanup.c 196/248.
2. call.c: only when !saved_in_inline_expansion, so only the outermost inline is marked.

**Tried.**  t5.c (added by the verifier) g/h: `__attribute__((cleanup))` variables (cleanup.c pair) and a static inline call: all 10 lines ran, no wrong or missing warning (same).

**Open.**  the cleanup.c pair (196/248) was not read for nesting; ab_on is read only when ab_on, as in tcc_ir_lt_inline_mark.

## `ab_in_loop`

- hash: 417ad0cb49
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  bit test: block b in loop l's member bitset.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `ab_slot`

- hash: 7351cd45fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  track slot of a vreg, -1 when not followed or out of range.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `ab_int_op`

- hash: 9f9f41b27c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  true for a non-complex operand of 8/16/32-bit integer btype.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  none

**Open.**  nothing

## `ab_value_vreg`

- hash: cf9405c043
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  the vreg whose value (not memory through it, not its address) an int operand reads, else -1.

**Needs.**  1. operand is an int of <=32 bits
2. a vreg value, not an lval deref of a pointer vreg
3. a local address (STACKOFF, non-lval) is not a value

**Checked by.**  1. ab_int_op, line 370.
2. irop_is_vreg_value, line 370.
3. lines 372-373.

**Tried.**  t3: `v = *q` with q a pointer var and a[v...] -> no false warning.

**Open.**  irop_is_vreg_value itself was not read.

## `ab_followable`

- hash: 0f0ae53502
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  true when v is a var/temp/param vreg in the map range whose address is not taken.

**Needs.**  1. v is a valid vreg of mapped type and position
2. no store through a pointer can change it (not addrtaken)
3. the interval's addrtaken flag is final at this point

**Checked by.**  1. lines 380-382.
2. line 384.
3. NOTHING beyond the frontend setting addrtaken; `!iv` counts as followable.

**Tried.**  t2, t4: variables whose address is taken (before and after the subscript, in a loop) are not followed, so no wrong value; the result is a missing warning (a[i] after `*p = 9`), a conservative limit, not filed. The judge gives t2 and t4 `o0` because their expect-warning lines ask for those warnings; bounds.c header comment lists "variables whose address is taken" as unknown to the check by design, so the o0 verdicts are the programs' wrong expectations, not a bug.

**Open.**  a variable whose address is taken but flagged only after the interval array is built was not found.

## `ab_follow`

- hash: 7f60431f35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  gives v a track slot if followable, not yet mapped and room is left; returns 1 when new.

**Needs.**  1. v >= 0 and followable
2. slot not already assigned
3. nt < AB_MAX_TRACK

**Checked by.**  1. line 390.
2. line 393.
3. line 393.

**Tried.**  t1-t4 ran all 8 lines, no wrong result.

**Open.**  a caller that follows a pointer-typed vreg (frees[].vreg) is by design.

## `ab_pval`

- hash: ac938decce
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns the abstract interval of an IR operand: either the interval of a known object's address, or the followed value from the current state.

**Needs.**
1. `op` names either a known object (via `ab_addr`) or a followed vreg/immediate (via `ab_val`).

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **4 of 4 lines** of `ab_pval` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (4 of 4 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_ptr_add`

- hash: bf1c10448b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Computes the abstract interval of a pointer-plus-integer (or pointer-minus-integer when sign is -1), preserving the object identity and remaining-bytes bounds.

**Needs.**
1. `p` is a pointer interval (has a valid `obj`).
2. `i` is an integer interval.
3. The arithmetic `p.lo + lo` and `p.hi + hi` does not overflow int64 before the int32 range check.
4. The remaining-bytes arithmetic `p.rlo - hi` and `p.rhi - lo` does not overflow int64.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **10 of 11 lines (not: 763)** of `ab_ptr_add` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (10 of 11 lines (not: 763)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_param_at`

- hash: 3d9f013967
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Finds the FUNCPARAMVAL instruction index for a given call_id and parameter index, scanning backwards from `at` up to 64 instructions, and returns -1 if the value is redefined before `at`.

**Needs.**
1. The search window (up to 64 instructions back, bounded by `from`) contains the FUNCPARAMVAL if one exists.
2. The value vreg obtained from the FUNCPARAMVAL is not redefined by any instruction between the found index and `at`.
3. `ab_value_vreg` correctly identifies the vreg whose value the FUNCPARAMVAL reads.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **10 of 18 lines (not: 780, 783, 787-792, 797)** of `ab_param_at` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (10 of 18 lines (not: 780, 783, 787-792, 797)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_alloc_call`

- hash: c7ac57a4e2
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Identifies whether the call at instruction `at` is to an allocator with known size arguments, and returns the FUNCPARAMVAL instruction indices of those arguments.

**Needs.**
1. The instruction at `at` is a FUNCCALLVAL with a non-lval symbol reference.
2. `objsize_alloc_size_args` correctly identifies the allocator and its size argument indices.
3. `ab_param_at` correctly locates the argument values.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **12 of 17 lines (not: 811, 814, 819-821)** of `ab_alloc_call` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (12 of 17 lines (not: 811, 814, 819-821)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_alloc`

- hash: 0077f5f103
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Computes the abstract interval of a pointer returned by an allocator call, and updates the object's recorded size bounds.

**Needs.**
1. `ab_alloc_call` returns 1 and provides valid parameter instruction indices.
2. The size arguments' intervals are correctly obtained via `ab_val`.
3. The multiplication `a.lo * b.lo` (for calloc-style) does not overflow int64.
4. The merged size bounds (`o->slo`, `o->shi`) correctly accumulate across all executions of the same call site.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **19 of 25 lines (not: 835, 844-848, 851)** of `ab_alloc` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (19 of 25 lines (not: 835, 844-848, 851)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_negate`

- hash: 602842f975
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns the negated comparison condition token for a given condition code.

**Needs.**
1. `cond` is one of the recognized comparison tokens (TOK_LT, TOK_GE, TOK_LE, TOK_GT, TOK_EQ, TOK_NE, TOK_ULT, TOK_UGE, TOK_ULE, TOK_UGT).

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **7 of 12 lines (not: 1162, 1165-1168)** of `ab_negate` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (7 of 12 lines (not: 1162, 1165-1168)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_narrow`

- hash: be534fb222
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Narrows the abstract state by a comparison at instruction ci, updating the intervals of the compared operands and their copy sources; returns 0 if infeasible.

**Needs.**
1. The comparison operands are followed (map to valid slots) or are immediates.
2. Pointer operands compare only within the same object.
3. `ab_constrain` correctly tightens intervals for the given condition.
4. `ab_copy_of` correctly identifies the source variable of a temporary copy, and that source has not changed since the copy.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **19 of 26 lines (not: 1195-1201)** of `ab_narrow` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (19 of 26 lines (not: 1195-1201)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_hull`

- hash: 8c67933a3d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Widens the destination interval to include the source interval (the join of two abstract values).

**Needs.**
1. Both `d` and `v` point to valid AbIv structures.

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **12 of 15 lines (not: 1217-1221)** of `ab_hull` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (12 of 15 lines (not: 1217-1221)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_join`

- hash: 59a5f0e7c6
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Joins a new abstract state into a destination: copies it if the destination has not been reached, otherwise hulls each slot.

**Needs.**
1. `dst` and `src` are arrays of at least `nt` AbIv entries.
2. `reached` is a valid byte indicating whether the destination has been initialized.

**Checked by.**
1. NOTHING
2. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **7 of 7 lines** of `ab_join` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (7 of 7 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_widen_lo`

- hash: 7421b0d635
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns the widened lower bound: the new value for the first two iterations, then 0 if both old and new are non-negative, else INT32_MIN.

**Needs.**
1. `h` is the current lower bound, `n` is the candidate new lower bound, `k` is the iteration count (non-negative).

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **2 of 2 lines** of `ab_widen_lo` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (2 of 2 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_widen_hi`

- hash: 8c932105c8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns the widened upper bound: the new value for the first two iterations, then -1 if both old and new are negative, else INT32_MAX.

**Needs.**
1. `h` is the current upper bound, `n` is the candidate new upper bound, `k` is the iteration count (non-negative).

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **2 of 2 lines** of `ab_widen_hi` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (2 of 2 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_edge`

- hash: 06f5dd698f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Propagates the current abstract state along a CFG edge to block `to` (or out of the function if -1), handling loop back-edges and loop-exit marking.

**Needs.**
1. `to` is a valid block index or -1.
2. The loop stack (`c->act`, `c->nact`) is consistent with the current analysis context.
3. The loop membership test `ab_in_loop` correctly identifies whether `to` is inside an active loop.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **15 of 15 lines** of `ab_edge` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (15 of 15 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_check`

- hash: 97e622789d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Checks a subscript site against the current abstract state and records an out-of-bounds hit if the index interval is provably outside the array bounds.

**Needs.**
1. The subscript site is valid and its vreg maps to a followed slot.
2. The current path is reachable (`c->cur[c->nt].lo` is 0).
3. For unsigned subscripts, the signed-to-unsigned conversion is correctly applied (only when the whole interval is negative).
4. The array bounds (`s->n - 1 + s->one_past`) are correct for the subscript site.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **12 of 28 lines (not: 1287-1290, 1293-1295, 1298-1307, 1310-1312)** of `ab_check` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (12 of 28 lines (not: 1287-1290, 1293-1295, 1298-1307, 1310-1312)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_dcheck`

- hash: fa8e172ad7
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Checks a pointer dereference against the current abstract state and records an out-of-bounds or use-after-free hit.

**Needs.**
1. The dereference site maps to a followed slot and the path is reachable.
2. The pointer has a known object (`v.obj`) and is a variable (`v.var`).
3. The remaining-bytes check `v.rhi < d->width` correctly proves past-the-end.
4. The offset interval does not straddle zero (otherwise no proof is possible).
5. The freed flag correctly tracks use-after-free.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING
5. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **13 of 32 lines (not: 1327, 1330-1332, 1335-1348, 1351-1355)** of `ab_dcheck` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (13 of 32 lines (not: 1327, 1330-1332, 1335-1348, 1351-1355)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_free`

- hash: e82949eb2d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Marks a freed pointer as released in the current state and detects double-free when the freed flag was already set.

**Needs.**
1. The free site's vreg maps to a followed slot (direct or via copy).
2. The path is reachable.

**Checked by.**
1. NOTHING
2. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **9 of 10 lines (not: 1365)** of `ab_free` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (9 of 10 lines (not: 1365)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_cond_wide`

- hash: 374a4c2f18
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns 1 if either operand of the comparison at ci maps to a slot marked as over-approximated (wide).

**Needs.**
1. The comparison operands map to followed slots (directly or via copy).

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **11 of 11 lines** of `ab_cond_wide` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (11 of 11 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_walk`

- hash: 46256ea366
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Walks the blocks of a loop (or the whole function if l < 0) once, processing each reachable block from its in-state.

**Needs.**
1. The loop's item list and count are valid.
2. Each block's in-state has been initialized (reach flag set).
3. Nested loops are correctly dispatched via `c->head_loop`.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **10 of 10 lines** of `ab_walk` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (10 of 10 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_pass`

- hash: 06cce90895
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Runs one pass over a loop body: resets body reach flags, sets the header in-state, clears back/exit state, then walks the loop.

**Needs.**
1. The loop structure (`l->body`, `l->nbody`, `l->head`) is valid.
2. The header state `h` is a valid array of `c->ns` AbIv entries.

**Checked by.**
1. NOTHING
2. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **9 of 9 lines** of `ab_pass` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (9 of 9 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_leq`

- hash: 35ca2b35a8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns 1 if abstract state `a` is less than or equal to state `b` in every slot (used for fixpoint termination).

**Needs.**
1. `a` and `b` are arrays of at least `nt` AbIv entries.

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **6 of 6 lines** of `ab_leq` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (6 of 6 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_site_cmp`

- hash: f509886c83
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Compares two subscript sites by their start instruction index for sorting.

**Needs.**
1. Both arguments are valid `IRAbSite` pointers with meaningful `start` fields.

**Checked by.**
1. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **3 of 3 lines** of `ab_site_cmp` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (3 of 3 lines); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_site_valid`

- hash: c856f24278
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns 1 if a recorded subscript site is still valid: its instruction range is in bounds, not inlined, and its index vreg is still read by an instruction in the range.

**Needs.**
1. The site's `start` and `end` are within the instruction count.
2. The site is not in an inlined body.
3. The vreg is still read by a non-NOP instruction in the site's range.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **8 of 11 lines (not: 1723, 1728, 1732)** of `ab_site_valid` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (8 of 11 lines (not: 1723, 1728, 1732)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_report`

- hash: 24cc61e6bf
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: reports

**Says.** Emits -Warray-bounds warnings for subscript sites with recorded out-of-bounds hits, suppressing those already reported by the frontend's level-1 analysis.

**Needs.**
1. The `said` suppression matches only the same subscript site (not a different array on the same line with the same index).
2. The hit's side, ranges, lo, hi, and first fields are correctly populated by `ab_check`.

**Checked by.**
1. NOTHING
2. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **8 of 20 lines (not: 1744-1750, 1753-1759)** of `ab_report` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (8 of 20 lines (not: 1744-1750, 1753-1759)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_collect_derefs`

- hash: c2e42206a8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Collects pointer dereference sites from the IR, skipping inlined bodies, NOPs, non-lvalue operands, and dereferences on lines that already have a subscript site.

**Needs.**
1. The line-based deduplication correctly identifies only dereferences that are the same access as a recorded subscript (not any unrelated access on the same line).
2. The operand filter correctly identifies genuine memory accesses (not pointer-to-pointer assignments).
3. The width of the access is correctly determined from the operand's btype.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **27 of 29 lines (not: 1772, 1792)** of `ab_collect_derefs` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (27 of 29 lines (not: 1772, 1792)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_dealloc_call`

- hash: acb5cb3c11
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Identifies whether the call at instruction `at` is a deallocator, returning the argument index (from 0) and the call id.

**Needs.**
1. The instruction at `at` is a FUNCCALLVAL or FUNCCALLVOID with a non-lval symbol reference.
2. `objsize_dealloc_arg` correctly identifies the deallocator and its argument index.

**Checked by.**
1. NOTHING
2. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **11 of 12 lines (not: 1814)** of `ab_dealloc_call` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (11 of 12 lines (not: 1814)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_collect_frees`

- hash: 3452357b2f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Collects deallocator call sites from the IR, recording the argument vreg and its copy source.

**Needs.**
1. `ab_dealloc_call` correctly identifies deallocator calls.
2. `ab_param_at` correctly locates the freed argument's value.
3. `ab_copy_of` correctly identifies the source variable when the argument is a temporary.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **16 of 17 lines (not: 1835)** of `ab_collect_frees` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (16 of 17 lines (not: 1835)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_var_name`

- hash: 5a75bcc0c9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: fact

**Says.** Returns the source-level name of a variable vreg by tracing through up to 4 levels of copies and pointer offsets, looking up the resulting vreg in the object table.

**Needs.**
1. The copy/offset tracing through ASSIGN, LOAD, ADD, SUB is bounded (4 levels, 16 instructions per level).
2. The resulting vreg matches an entry in `ir->ab_objs` with a valid token.

**Checked by.**
1. NOTHING
2. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **19 of 23 lines (not: 1857, 1860, 1864, 1873)** of `ab_var_name` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (19 of 23 lines (not: 1857, 1860, 1864, 1873)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `ab_freport`

- hash: 951888536c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09; completed 2026-12-15
- kind: reports

**Says.** Emits -Wuse-after-free warnings for dereferences of freed pointers and for double-frees.

**Needs.**
1. The `dhits[i].freed` flags are correctly set by `ab_dcheck`.
2. The `free_hit[i]` flags are correctly set by `ab_free`.
3. `ab_var_name` correctly resolves the variable name for the warning message.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_uaf3.c` (`// diag: -Warray-bounds=2 -Wuse-after-free`, including loops, widening, pointer arithmetic, and a `use-after-free` diagnostic) ran **13 of 18 lines (not: 1889, 1897-1901)** of `ab_freport` (`same`).

**Open.** Coverage verified on `ab_uaf3.c` (13 of 18 lines (not: 1889, 1897-1901)); edge-case inputs outside that program (such as `AB_MAX_*` caps, double-free diagnostics, and multi-way pointer joins) remain unexercised.

## `tcc_ir_ab_check`

- hash: 515ac64caf
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10; completed 2026-12-15
- kind: fact

**Says.** Analyzes a function's IR to emit -Warray-bounds and -Wuse-after-free warnings by tracking subscript indices and pointer offsets through a dataflow analysis over the CFG.

**Needs.**
1. `ir->ab_on` or `ir->ab_uaf` is true (the diagnostic pass is enabled).
2. The IR contains no IJUMP, SETJMP, NL_SETJMP, SWITCH_TABLE, or asm-goto instruction.
3. If `ir->ab_on` is false, a recognized deallocator call must exist (any_free).
4. After filtering, at least one valid subscript site, deref, or free remains to analyze.
5. The CFG builds successfully with at most AB_MAX_BLOCKS blocks.
6. The CFG is reducible with at most AB_MAX_LOOPS natural loops.
7. The analysis state space (number of tracked vregs × blocks) fits within AB_MAX_STATE.

**Checked by.**
1. `source/ir/lifetime.c: tcc_ir_ab_check` (the caller gate `if (ir->ab_on || ir->ab_uaf)`)
2. L2004–2006
3. L1997–2000
4. L2020
5. L2023–2025
6. L2029
7. L2051

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ab_test.c` (`// diag: -Warray-bounds=2`) ran **106 of 118 lines** of `tcc_ir_ab_check` (`same`; unreached: L1994, 1998–2000, 2005–2006, 2025–2027, 2030, 2052, 2072, 2080, 2095).

**Open.** Unreached lines (L1994, 1998–2000, 2005–2006, 2025–2027, 2030, 2052, 2072, 2080, 2095) cover the early-bailout paths (empty function, `no_free`, `IJUMP`/`SETJMP`/asm-goto rejection, `AB_MAX_BLOCKS`/`AB_MAX_LOOPS`/`AB_MAX_STATE` caps) and non-`inline-asm` paths modifying tracked locals.

## `ab_eval`

- hash: 7280ebc3bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the interval (and, for pointer + integer, the object and offset/remaining-size range) that instruction q's destination holds, from the current state; AB_TOP when unknown.

**Needs.**
1. Every interval returned contains every int32 value (as a bit pattern) the op can produce for operands in their intervals; unsigned values are held as the same bit pattern in the signed range.
2. Overflow of int32 widens to TOP (ab_fit) instead of wrapping into a false narrow range.
3. Shift counts outside 0..31, divisors that may be 0, INT_MIN/-1 give TOP.
4. Signed ops (DIV, IMOD, SAR) and unsigned ops (UDIV, UMOD, SHR) read negative bounds in the right sense.
5. ZEXT: width taken from the narrower of source and dest; negative or too-large input gives [0, 2^w-1].
6. A pointer operand keeps its object only through ADD/SUB of an integer; in any other op its offset interval is not mistaken for an integer value.
7. ptr +/- int: offset range and remaining-size range move in opposite directions and neither overflows int32.
8. p - q of two pointers, and int - ptr, give no pointer result.
9. LOAD/STORE/ASSIGN copy faithfully (narrowing to a smaller dest is the caller's type clamp).

**Checked by.**
1. 939-1016 per op (reasoned; random expressions over +,-,*,/,%,&,|,^,<<,>> judged in gen1-4: no false warning)
2. 559 ab_fit, 939/941/943-947/951
3. 949/953/957 (k range), 983/989 (k==0, k<=0), 1001 (INT32_MIN), 986-987 (-1 case overflows to TOP via ab_fit)
4. 986-987 (DIV sign), 989 (UDIV k<=0 rejects unsigned >=2^31 divisors), 961-965, 1012-1013
5. 886-896
6. NOTHING for the integer ops (AND, SHL, SHR, MUL, DIV, ...): s1/s2 come from ab_val, which returns the slot's lo/hi, and for a pointer slot those are the offset. The caller (1057-1059) clears obj and rlo/rhi but keeps lo/hi, so `(uintptr_t)(buf+9) * 1` is read as the integer 9.
7. 760-767 (ab_ptr_add), 764/766 overflow tests
8. 931-932, 925-930 (SUB with the pointer second)
9. 877, caller 1061

**Tried.**
- 6: out/p2.c f4, out/p3.c f4: pointer cast to integer, then SUB/AND/compare. No false warning, because the pointer difference of two pointers goes TOP (931) and a definite wrong claim would need a program that depends on the real address. No valid program found. Attacked, not guarded.
- 1-4, 9: out/p1.c, p3.c, p4.c and generated out/gen1..4.c (about 230 functions, random nested expressions on int/unsigned with small constants, index t[1] with real index 0): no false "outside" warning at any level.
- 7: out/p2.c f1-f3 (p + (k&3), p - m>>14, p[-i] loops): same.

**Open.**  ZEXT (880-896) and the LEA case (878) never ran in any program (casts to unsigned char/short, params of those types; IR apparently uses other ops). Not reached either: 913-914 (default), 921-923 and 927-929 only partly, 950/954/958-960 (SHL/SAR/SHR with a non-constant count), 969-996 partly (UDIV, DIV with k<0), 1001-1008 (IMOD with negative divisor), 1013. So conditions 5 and the negative branches of 4 are reasoned only. Condition 6 is a suspected unsoundness for pointer-as-integer arithmetic that I could not turn into a valid program with a definite wrong warning (it needs address-dependent values).

## `ab_slice`

- hash: 07c61fd444
- status: draft
- report: bounds-slice-8-pass-limit-drops-chain.md, bounds-slice-misses-unrelated-guard-false-positive.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Populates `c->map` with every followable vreg on which array subscripts, pointer dereferences, deallocators, related branch conditions, and loop-with-site conditions depend.

**Needs.**
1. Every seed vreg (`frees`, `sites`, and `derefs` when `ir->ab_on`) is followed unless address-taken or past `AB_MAX_TRACK`.
2. Every backward dependency chain from a followed vreg through defining instructions reaches its inputs without dropping due to pass-count or ordering limits.
3. For `!ir->ab_on` (`-Wuse-after-free` alone), every forward copy / `LOAD` / `STORE` / `ADD` / `SUB` from a followed pointer is also followed.
4. Every branch condition operand that can prune an infeasible path reaching a site/deref/free (including guards on unrelated variables) is followed so `ab_narrow` can detect contradictory conditions.
5. `c->nt` stays within `AB_MAX_TRACK` and `rel` stays within `[TCCIR_VREG_TYPE_VAR..TCCIR_VREG_TYPE_PARAM]`.

**Checked by.**
1. `bounds.c:485-495` and `ab_follow` (`bounds.c:387-397`).
2. NOTHING — `bounds.c:496` stops after `pass < 8` forward scans (`b3_slice_chain9.c` -> `o0`).
3. `bounds.c:523-526` (forward propagation on `ASSIGN`/`LOAD`/`STORE`/`ADD`/`SUB`).
4. NOTHING — `bounds.c:541-548` skips branch operands when neither loop-with-site nor `ab_related` holds (`b4_slice_unrelated_guard.c` -> `o0`).
5. `bounds.c:393` (`c->nt >= AB_MAX_TRACK`) and `bounds.c:482,509` (`ab_followable`).

**Tried.**  `b9_uaf_only.c` (`same`, 52/55 lines) exercised UAF-only forward slicing; `b7_loop_uaf.c` (`same`, 51/55 lines) exercised loop conditions and deref slicing; `b3_slice_chain9.c` (`o0`) broke (2); `b4_slice_unrelated_guard.c` (`o0`) broke (4).

**Open.**  `AB_MAX_TRACK == 128` cap silently stops following extra vregs in large functions.

## `ab_instr`

- hash: eacdd3e1ab
- status: draft
- report: bounds-eval-pointer-bitwise-uses-offset.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Updates `c->cur[s]` for the vreg defined by instruction `i`, computing intervals, pointer object/remaining-byte bounds, `.wide`, `.var`, and `.freed`.

**Needs.**
1. Inlined (`c->inl[i]`) and non-32-bit-int (`!ab_int_op(d)`) destinations become `AB_TOP`.
2. In `!ir->ab_on` mode, `.freed` propagates only through `ASSIGN`/`LOAD`/`STORE`/`ADD`/`SUB`.
3. Non-pointer-preserving ops clear `obj`, `rlo`, `rhi` AND must not evaluate pointer operands' object-relative offsets as integer addresses in `ab_eval`.
4. Narrow integer types (`int8`/`uint8`/`int16`/`uint16`) clamp/reset out-of-range intervals to `ab_type_range(d)`.
5. `.wide` propagates from inputs and `c->cur[c->nt].lo`; `.var` is set for `VAR`/`PARAM` pointers; `.freed` propagates through pointer copies and `ADD`/`SUB` and clears on redefinition by other ops.

**Checked by.**
1. `bounds.c:1036-1037`.
2. `bounds.c:1038-1050`.
3. Partial: `bounds.c:1057-1059` clears `obj`/`rlo`/`rhi` after `ab_eval`, but NOTHING in `ab_eval` (`bounds.c:883,935`) checks `a.obj || b.obj` for `ZEXT`/`MUL`/`SHL`/`SAR`/`SHR`/`AND`/`OR`/`XOR`/`DIV`/`UDIV`/`IMOD`/`UMOD` (`b1_ptr_bitwise.c` -> `o0`).
4. `bounds.c:1061-1063`.
5. `bounds.c:1066-1086`.

**Tried.**  `b6_dreport_variants.c` (`same`, 37/47 lines) and `b7_loop_uaf.c` (`same`, 35/47 lines) exercised alloc, pointer arithmetic, type range, `.var`, `.wide`, and `.freed`; `b1_ptr_bitwise.c` (`o0`) broke (3).

**Open.**  None beyond `bounds-eval-pointer-bitwise-uses-offset.md`.

## `ab_constrain`

- hash: 8af4c1727d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Narrows intervals `*x` and `*y` under `x COND y` and returns `0` iff the condition is proven infeasible.

**Needs.**
1. Signed `<`, `<=`, `>`, `>=` avoid 32-bit overflow when subtracting/adding 1 (`INT32_MIN`/`INT32_MAX` boundaries).
2. Unsigned `<`, `<=`, `>`, `>=` handle negative signed-32 representations (`>= 0x80000000u`) soundly without wrapping or false infeasibility.
3. `==` intersects `[lo, hi]` and synchronizes both operands; `!=` trims singleton endpoints without underflow/overflow.
4. `x->lo <= x->hi && y->lo <= y->hi` decides feasibility.

**Checked by.**
1. `bounds.c:1113-1118` (uses `int64_t` and checks `y->hi == INT32_MIN || x->lo == INT32_MAX`).
2. `bounds.c:1095-1111` (delegates to signed when same-sign; clamps `x` to `[0, y->hi - !eq]` when `y->lo >= 0`; leaves cross-sign `y` conservative).
3. `bounds.c:1130-1150`.
4. `bounds.c:1152`.

**Tried.**  `b10_loop_coverage.c` (`same`, 34/54 lines) and `b7_loop_uaf.c` (`same`, 33/54 lines); `b8_constrain_unsigned.c` (`o0`) confirmed unsigned wrap-around `u >= 4u && u <= 5u` safely stays `[0, 5]` (conservative, no false positive); `b5_constrain_eq.c` (`o0`) showed `ab_narrow` does not track `a + 4` literal stackoff in `CMP`.

**Open.**  In `TOK_EQ` (`bounds.c:1135`), `*y = *x` copies `.var`/`.wide`/`.freed`/`.rlo`/`.rhi` asymmetrically when two same-object pointers are compared (`a + 4 == q` vs `q == a + 4`), though `ab_narrow` currently ignores `Addr[StackLoc]` in `CMP` so `.var` mismatch is masked.

## `ab_block`

- hash: a664155d72
- status: draft
- report: bounds-block-wide-branch-join-silences-rest.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Abstractly executes checks, frees, instructions, and edge narrowing/propagation for basic block `b`.

**Needs.**
1. Budget guard (`AB_BUDGET`) sets `c->abort` to bound compile time.
2. Sites, derefs, and frees at instruction `i` run before instruction `i`'s state update (`ab_instr`).
3. `JUMPIF` narrows `tmp` and `tmp2` with `cond` and `ab_negate(cond)` and only propagates feasible edges.
4. When a branch condition is `.wide`, only paths that may not execute get `nt.lo = 1`, and post-branch merge blocks reachable unconditionally must not stay marked `nt.lo = 1`.
5. `noreturn` / `TRAP` (`tcc_ir_cfg_instr_ends_flow`) outside inlined bodies marks enclosing active loops `has_exit = 1`.

**Checked by.**
1. `bounds.c:1396-1400`.
2. `bounds.c:1402-1413`.
3. `bounds.c:1421-1448`.
4. NOTHING — `bounds.c:1437-1444` sets `nt.lo = 1` on both `tmp` and `tmp2` (outside loop exits), which `ab_hull` keeps `1` at the join block (`b2_wide_cond_join.c` -> `o0`).
5. `bounds.c:1452-1459`.

**Tried.**  `b10_loop_coverage.c` (`same`, 42/51 lines) and `b7_loop_uaf.c` (`same`, 38/51 lines) exercised `JUMPIF`, `JUMP`, `RETURNVALUE`, `noreturn`, and `ab_cond_wide`; `b2_wide_cond_join.c` (`o0`) broke (4).

**Open.**  None beyond `bounds-block-wide-branch-join-silences-rest.md`.

## `ab_loop`

- hash: 3fb49df31b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Analyzes natural loop `li` by unrolling up to `AB_UNROLL` definite iterations when `l->has_site`, then widening to a post-fixpoint, narrowing twice, marking `.wide`, and running one quiet pass to propagate loop exits.

**Needs.**
1. Unrolling stops immediately if `!l->back_reach` (loop terminated) or `l->has_exit` (uncertain exit reached) or `c->abort`.
2. Widening/narrowing disables checking (`c->checking = 0, c->uaf_ok = 0, l->quiet = 1`) and terminates via `ab_widen_lo`/`ab_widen_hi` and `ab_leq`.
3. Any slot whose `[lo, hi]` or `[rlo, rhi]` grew during widening/narrowing is marked `.wide = 1` before the final exit-propagating pass.
4. `c->uaf_ok` and `c->checking` are restored around the final pass (`c->uaf_ok` restored before final pass, `c->checking` after) and `c->act` / `l->active` / `l->back` are cleaned up on all exit paths.

**Checked by.**
1. `bounds.c:1517-1528`.
2. `bounds.c:1532-1579`, `ab_widen_lo`/`ab_widen_hi` (`bounds.c:1241-1249`), `ab_leq` (`bounds.c:1494-1501`).
3. `bounds.c:1581-1583`.
4. `bounds.c:1584-1599`.

**Tried.**  `b10_loop_coverage.c` (`same`, 67/76 lines) exercised definite unrolling, `has_exit` break, widening/narrowing, `.wide` marking, and negative induction variable widening; `b7_loop_uaf.c` (`same`, 25/76 lines) exercised definite-trip UAF inside a loop.

**Open.**  Widening/narrowing loops (`bounds.c:1546-1578`) do not merge `nh[s].wide` or `nh[s].var` into `h[s]`, though `VARS`/`PARAMS` get `.var = 1` in `ab_instr` and changed ranges get `.wide = 1` at line 1582.

## `ab_dreport`

- hash: 18c7ac17e1
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Formats and emits `-Warray-bounds` diagnostics and declaration/allocation/offset notes for every out-of-bounds pointer dereference recorded in `c->dhits`.

**Needs.**
1. Skips entries with `!h->side`; `d->width` is non-zero before `% w` and `/ w`.
2. Distinguishes `AB_OBJ_FRAME`, `AB_OBJ_GLOBAL`, and `AB_OBJ_ALLOC` (checking `o->slo <= o->shi`), plus unknown/merged objects (`o == NULL` or `h->obj <= 0`).
3. Uses byte-offset phrasing when unaligned or `h->partial` is set, and array-subscript phrasing when aligned and `!h->partial`.
4. Emits matching declaration/allocation note and subscript/offset range note.

**Checked by.**
1. `bounds.c:1915-1918`, guaranteed `w > 0` by `ab_collect_derefs` (`bounds.c:1787`).
2. `bounds.c:1919-1945`.
3. `bounds.c:1916,1941-1966`.
4. `bounds.c:1967-1980`.

**Tried.**  `b6_dreport_variants.c` (`same`, 52/60 lines) exercised partial frame byte access, global array range, struct pointer subscript, and `malloc` size-range allocation notes.

**Open.**  Nothing.
