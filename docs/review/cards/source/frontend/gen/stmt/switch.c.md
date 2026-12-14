# source/frontend/gen/stmt/switch.c

## `gcase`

- hash: 0621fda807
- status: draft
- report: switch-case-sign-of-unpromoted-type.md, switch-empty-case-range-loses-cases.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits the compare chain / binary search for the sorted cases in `base`, jumping to each case's `ind`, and returns the head of the jump chain to default.

**Needs.**
1. The entries are ordered by the same signedness and width that the emitted comparisons use.
2. Every entry has `v1 <= v2`.
3. Entries do not overlap and are sorted.
4. The compare type holds every value of the switch operand and of the cases.
5. The switch value is not a compile-time constant at the compares (a folded compare makes `test_gen` return `p->ind` or `dsym` unchanged, and line 291 would patch it).
6. The switch value is the same at every compare (read once).
7. Every default jump is on the returned chain; match jumps are not.
8. A value below a range's `v1`, after the left part, goes to default and not into the right half.

**Checked by.**
1. NOTHING (broken for narrow unsigned types).
2. NOTHING (`block.c: TOK_CASE` only warns).
3. `switch.c: case_sort` lines 49-66.
4. lines 247-249; `block.c: TOK_SWITCH` `is_integer_btype`.
5. `block.c: TOK_SWITCH` `block_switch_value_copy`, or reuse of a temp/param vreg only.
6. same place as 5.
7. lines 267, 278, 286, 293, 305.
8. line 293 (the recursion ends with `JUMP dsym`).

**Tried.**
- 1: `out/uc.c`, `us.c`, `rng2.c` broke it (o0). `out/bf.c` (unsigned:5 field), `bi2.c` (unsigned _BitInt 40 and 64): same.
- 2: `out/empty.c`, `emerge.c` broke it (o0).
- 4, 7, 8: `out/bi.c` (64-bit extremes), `misc.c` (INT_MIN/MAX, ranges, loop), `last.c` (range last, all 32 lines ran): same; attacked, guarded by the lines above.

**Open.**  `_Bool` and unsigned bit-fields with negative *ranges*, `__int128` on x86_64, yasc tagged switches and `-fsanitize` were not run. `switch_head` (moves the dispatch) was not reviewed. The failing programs are wrong at every level (checked at verification).

## `gcase_jump_table`

- hash: 9266504fa9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits `index = value - min`, a JUMPIF to the default chain when `index >u max - min`, and a SWITCH_TABLE on a
new table that maps each index to its case's instruction (holes to default); returns the JUMPIF, leaves the value on vtop.

**Needs.**
1. The cases are non-empty, sorted by the switch type's signedness, without duplicates, so p[0] and p[n-1] are min and max.
2. `max - min + 1` fits an int and a table the backend can emit.
3. Every case is a single value (only v1 is entered in the table).
4. The switch value is at most 32 bits.
5. The value is a plain integer in a vreg, evaluated once: bitfield extracted, not a constant, an lvalue or flags.
6. `value - min` wraps modulo 2^32 and is neither trapped nor assumed free of overflow (signed value far from min).
7. The bounds comparison is unsigned.
8. Case values converted to the switch type give the same matches as conversion to the promoted type.
9. Every case has a valid target, and every unfilled entry and the JUMPIF end at the default label or the switch's end.
10. The table id the caller patches is the table made here.
11. Later passes that move or delete instructions remap the table targets and count them as edges.
12. The backend's index sequence and in-text table work for any accepted size.

**Checked by.**
1. block.c:1248 (case_sort); switch.c:102
2. switch.c:110 (size of emitted code: NOTHING beyond that bound)
3. switch.c:125
4. switch.c:130
5. block.c:1278 (copy), block.c:1287 (bitfield), block.c:1223 (`tcc_ir_codegen_cmp_jmp_set`)
6. NOTHING explicit: gen_op adds no -ftrapv / UBSan check (those live in op/ubsan.c, not called from here); no line stops
   a later pass from using signed no-overflow on this subtraction
7. switch.c:210 (TOK_UGT)
8. NOTHING (value64 at block.c:1366 takes the unpromoted type; no difference found)
9. block.c:1376, block.c:1246, block.c:1302-1327
10. block.c:1293 with switch.c:149
11. Other functions (switch_head.c, compact_nops.c, dce.c, ...); one open report: pu-guard-switch-entry-skips-the-guard.md
12. NOTHING seen here (arm-thumb-emit.c reserves the literal pool before the sequence)

**Tried.**
- 6: INT_MIN / INT_MAX against positive and negative case blocks, with -fsanitize=undefined (a1) and -ftrapv (b1), and a later `x > 0` test (a2): same.
- 8: unsigned char with `case 256`, signed char at -128, short from a wider int, _BitInt(3)/(5), _Bool with cases 0..3 (a2, a3, b3, c2): same.
- 5: bitfields, constant switch value, `p[i]++`, volatile, address-taken local, comparison result (a3, b3): same.
- 9: Duff's device, case in dead code and in a loop, nested switch in the controlling expression, inlined switch (b2): same.
- 2, 12: 1500 cases over a span of 2999 with many literals (c1): same.
- yasc enum and unsigned char switch (c3): same.

**Open.**  Attacked, not guarded: 6, 8, 12. Tables near the 65536 limit were not run. Passes that consume the table (11)
and the codegen.c offset backpatch were not reviewed. 9 programs, all "same"; all 21 lines ran.

## `case_cmp`

- hash: 2e697c7742
- status: draft
- report: switch-case-sign-of-unpromoted-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Three-way compare of two 64-bit case values, unsigned or signed by the type of the current switch's controlling value.

**Needs.**  1. cur_switch is the switch whose cases are compared.
2. Case values are converted/ordered by the type the dispatch comparisons use (the promoted type).

**Checked by.**  1. switch.c: case_sort / block.c TOK_CASE run with cur_switch == the switch being parsed (end_switch pops it only after case_sort).
2. NOTHING in this function: for unsigned char/short, v1/v2 are made unsigned while gcase compares in int (known report).

**Tried.**  Unsigned int, long long and unsigned long long switches with values at 0, 0x7FFF.., 0x8000.., 0xFFFF.. and negative signed ones (d1.c, e1.c): correct at all levels.

**Open.**  Only the report's case (negative labels on unsigned narrow type) is wrong.

## `case_cmp_qs`

- hash: eb11463ef4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  qsort adapter: orders two case_t pointers by v1 through case_cmp.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  trivial

**Open.**  nothing

## `case_sort`

- hash: 26b8da7c4d
- status: draft
- report: switch-empty-case-range-loses-cases.md, switch-case-sign-of-unpromoted-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Sorts the cases by v1, rejects overlaps as duplicate case value, and merges adjacent labels with the same landing index into one range, compacting sw->p in place.

**Needs.**  1. Every entry has v1 <= v2 (a sorted-by-v1 list then has v2 monotone enough for the overlap test against the last kept range).
2. The order used equals the order the dispatch uses.
3. v2+1 does not wrap to a real v1 (merge test).
4. On the error path sw->p[0..n) holds each live pointer exactly once (end_switch frees them).
5. Only labels with no code between them (same ind) are merged.

**Checked by.**  1. NOTHING (known report: empty range reaches case_sort).
2. NOTHING for narrow unsigned types (known report); otherwise case_cmp.
3. Sorted order plus the duplicate test run first: v1 == v2+1 wrap would need an earlier overlapping range, which line 58 rejects.
4. line 62-63: memmove closes the gap before tcc_error, and freed *out entries are overwritten.
5. line 67 compares ind.

**Tried.**  d1.c d2.c e1.c: runs of adjacent labels, merges that span unsorted source order, extremes of 64-bit signed and unsigned, ranges next to single labels: all correct at every level. The error path (line 60-65) was not run: it needs an invalid program the judge rejects.

**Open.**  The duplicate error path and its recovery-mode caller were not exercised.

## `switch_can_use_jump_table`

- hash: 16bfcc9bc2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Decides whether the switch may be lowered to a TBB/TBH style jump table: optimised, >=4 cases, span < 65536, density >= 50%, no ranges, not long long.

**Needs.**  1. A table is only chosen when every case is a single value and sw->p is sorted so p[0]->v1 is the minimum and p[n-1]->v2 the maximum.
2. span arithmetic does not overflow; range fits the table index.
3. The switch value, after subtracting min in int, compares correctly with the unsigned range.
4. Types wider than int are excluded.

**Checked by.**  1. case_sort ran before (block.c); loop line 123-127 rejects ranges.
2. line 109-112 unsigned subtraction, span >= 65536 rejected.
3. gcase_jump_table: subtraction and TOK_UGT; for narrow types with negative labels see the known report.
4. line 130 rejects VT_LLONG (pointers are 32-bit).

**Tried.**  a1.c e1.c c1.c: tables over unsigned values near 0xFFFFFFFF, signed near INT_MIN/INT_MAX, signed char/short/unsigned char/short, bitfields: correct. a2.c b1.c b2.c: hit at -O1/-O2/-Os, not this function: main loads the unsigned short array element with ldrsh.w (sign-extended) before the call, so f gets 0xFFFFFFFC.. and goes to default; -fno-indexed-memory gives the host output at -O1 (known: flat-deref-indexed-scaled-load-drops-unsigned.md). The table code of f itself is correct (disassembly).

**Open.**  enum switches with unusual underlying types were not tried.

## `tcc_ir_add_switch_table`

- hash: 83d2d33815
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates a TCCIRSwitchTable, fills every slot with the default and then the case slots with the case landing indices; returns its id.

**Needs.**  1. max_val - min_val + 1 matches the caller's range and is <= 65536.
2. Each case's v1 lies in [min,max].
3. Default entries are patched later by the caller (-1 until def label known).
4. Table id equals num_switch_tables before the call.

**Checked by.**  1. switch_can_use_jump_table line 110 and 112.
2. range check at line 169 silently skips an out-of-range one, but sorting makes it unreachable.
3. block.c after gcase: rewrites targets[k] < 0.
4. block.c line 'switch_table_id = num_switch_tables'.

**Tried.**  a1.c c1.c e1.c all exercised the table: correct.

**Open.**  Memory of switch_tables is released elsewhere (not checked).

## `end_switch`

- hash: eb59bdfae4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the case list and its entries, pops cur_switch and frees the switch_t.

**Needs.**  1. cur_switch is the switch to end and sw->p holds each live case exactly once.
2. Nothing else keeps pointers into the freed entries.

**Checked by.**  1. case_sort keeps the list consistent even on the error path (lines 62-63); recover.c loops end_switch until the saved switch.
2. Cases are consumed before end_switch in block.c.

**Tried.**  Normal runs of every program: no ASan crash under the judge (it builds the host side only; tcc itself was not run under ASan).

**Open.**  Recovery-mode calls from recover.c were not exercised.
