# source/opt/ra/fma_fusion.c

## `fma_nops`

- hash: 9cbf041f55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Number of pool operands an instruction reads/writes, including the 4th slot of MAC, indexed load/store and SELECT.

**Needs.**
1. none beyond the types (trivial)

**Checked by.**
1. n/a

**Tried.**  none

**Open.**  Counts agree with the ops that keep pool[base+3] (config.c, sra.c list); an op with an unlisted 4th slot would be undercounted in the census, none found.

## `fma_temp_pos`

- hash: 74f24d98de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  TEMP position of a non-lval operand with a vreg, else -1.

**Needs.**
1. none beyond the types (trivial)

**Checked by.**
1. n/a

**Tried.**  none

**Open.**  nothing

## `fma_census`

- hash: 20061d4d6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Counts per-TEMP mentions (all operand slots, lval included) and defs (saturating at 2) with the def index.

**Needs.**
1. every operand slot of a live instruction is visited (nops matches the pool layout)
2. a def through lval dest is not a def (it is a use of the pointer), but still a mention
3. temps beyond ntemp are ignored safely

**Checked by.**
1. fma_nops:50-53 (layout from irop_config + 4-slot ops)
2. fma_census:88 via fma_temp_pos:59 (is_lval -> -1); mention counted at :82-84
3. :83 and :89 bound checks

**Tried.**  Looked at op layouts in gen/config.c; a LOAD_POSTINC-style src update is not a def here, see fma_operands_stable.

**Open.**  nothing

## `fma_is_f32`

- hash: 68d07b1fc0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a plain float32 operand, not complex.

**Needs.**
1. none beyond the types (trivial)

**Checked by.**
1. n/a

**Tried.**  none

**Open.**  nothing

## `fma_product_def`

- hash: c9a7591da2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of the FMUL defining a TEMP that has one def and one use, def before use, all f32; else -1.

**Needs.**
1. op is a TEMP, not lval
2. exactly one def and no other use (mentions==2)
3. def precedes use
4. def is an all-f32 FMUL

**Checked by.**
1. :109-113 via fma_temp_pos
2. :112
3. :115
4. :118-119

**Tried.**  Programs p1, p2 (fused path ran, output equal at all levels).

**Open.**  The use must be the add itself: guaranteed because mentions==2 counts the def and the mention in the add (operand taken from the add).

## `fma_operands_stable`

- hash: cebfda9271
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the multiply's two operands hold the same values when read at `use`.

**Needs.**
1. straight line, no label in (def,use]
2. memory operands: no store/call/volatile in between
3. register operand vreg not redefined by a dest in (def,use)
4. no other write to the operand's vreg that is not a dest (e.g. UPDATES_SRC such as LOAD_POSTINC src1 pointer, asm outputs)

**Checked by.**
1. fma_operands_stable:132-136
2. :139
3. :146-153
4. NOTHING (only dests are compared; range_preserves_memory allows IR_HZ_UPDATES_SRC)

**Tried.**  4: p1/p2 (pointer operand `*p` with p++ between def and use): lines 148-152 never ran there, so no instruction stood between a fused FMUL and its add (contraction is per expression; a p++ in another statement never separates the pair). p3.c (opus verification; `a * b + (float)(n * 3 + 1)` and similar, integer ops with dests between the FMUL and the add): 148-151 ran, same at every level. No LOAD_POSTINC exists before this pass in the dumps.

**Open.**  Whether any pass before ra:fma emits LOAD_POSTINC/STORE_POSTINC with a pointer used as a fused lval operand of an FMUL; not found.

## `fma_try`

- hash: 19f1236866
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Rewrites FADD/FSUB whose one operand is a single-use FMUL temp into FMA/FMS/FNMS with the product's operands, a fresh 4-slot pool region, and NOPs the multiply.

**Needs.**
1. contraction allowed at this add (fast or fp_contract bit)
2. dest, s1, s2, product all f32
3. product single use, defined earlier, operands stable
4. FSUB sign mapping: src2 product -> FMS (accum - a*b); src1 product -> FNMS (a*b - accum)
5. 4 contiguous operands in the pool

**Checked by.**
1. :162
2. :167 and fma_product_def:118-119
3. :172-179
4. :182
5. :189-195

**Tried.**  p1, p2: fused FMA at -O1+, equal to host. p3.c (opus verification): `p[0] * a - (float)(...)` (product as src1, the 176-179 path, FNMS) and `c - x * a * b` (product as src2, FMS): same at every level.

**Open.**  If FADD has s2 non-product and s1 product but s2's fusion failed on stability, falls back to s1; checked by reading only. The a*b+c*d double-product case: the later product fuses.

## `ra_fuse_fma`

- hash: a871e696cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pass driver: census once, then try each instruction; returns the number of fusions.

**Needs.**
1. FMA hardware and contraction mode enabled
2. census remains valid after earlier fusions

**Checked by.**
1. :204
2. comment :226-228: a fusion only moves operand reads later and removes a single-use temp

**Tried.**  p1, p2 ran the full path; census staleness not attacked beyond reading.

**Open.**  A fusion makes the accumulator... nothing known open except stale def_idx after pool growth (indices are instruction indices, stable).
