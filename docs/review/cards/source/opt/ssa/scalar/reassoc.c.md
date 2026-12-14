# source/opt/ssa/scalar/reassoc.c

## `reassoc_combine`

- hash: e70539c4a0
- status: draft
- report: reassoc-wraps-signed-add-constant.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges the immediates of `(x inner c1) outer c2` into one opcode and constant, or returns 0 when the pair does not reassociate or a shift sum reaches 32.

**Needs.**  1. Both ops are the same associative op, or an ADD/SUB mix.
2. 32-bit wraparound of the constant matches the operand width (callers must pass 32-bit-wide values only).
3. Shift sum c1+c2 stays in 0..31 (SHL/SHR/SAR); ROR sum is taken mod 32.
4. The SUB result is flipped to ADD/SUB with a nonnegative magnitude (INT_MIN negates through unsigned).
5. Signed ADD/SUB merge does not overflow (open report).

**Checked by.**  1. lines 43-58: op equality tests. 2. lines 44-55 unsigned arithmetic; the width is the callers' job (reassoc_bin does not exclude 64-bit, but 64-bit constants never arrived as IMM32 pairs in my runs). 3. line 65, line 68. 4. lines 46-52. 5. NOTHING here (report reassoc-wraps-signed-add-constant.md).

**Tried.**  a2.c: unsigned/INT_MIN/0x80000000 edge constants for every ADD/SUB pair, MUL, AND/OR/XOR, SHL/SHR/SAR sums of 31 and 32, ROR; 26 of 29 lines ran, same. a1.c/c1.c: 64-bit and narrow-type chains never reach the body (casts separate; 64-bit not combined): same.

**Open.**  Lines 54-55 (SUB,SUB) and 69 (default) not reached by any program; ROR combination only reached through a source rotate idiom that may not produce TCCIR_OP_ROR.

## `reassoc_consts_cancel`

- hash: 69001d62b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the signed sums c1*s1 + c2*s2 of the two ADD/SUB immediates are zero, computed in 64 bits.

**Needs.**  1. Immediates are read at full width (32-bit operands only).
2. Op1 and op2 are each ADD or SUB (else the else-branch treats it as SUB).

**Checked by.**  1. line 81-82 irop_get_imm32 truncates an I64 pool constant to 32 bits; NOTHING here prevents a 64-bit pair, but add_cancel's callers never let one through (f1.c: consts_cancel ran, base_unchanged did not, so it returned 0 or 64-bit constants did not arrive). 2. lines 229-230 in the caller.

**Tried.**  f1.c: (a+0x100000005LL)+(a-5LL) and variants, where truncation would give a false cancel; same. e1.c: all 6 lines ran on 32-bit pairs incl. 0x80000000, same.

**Open.**  Why the 64-bit pair is rejected before base_unchanged was not traced; if 64-bit constants ever arrive as IMM32/I64 the truncation is a false cancel.

## `reassoc_base_unchanged`

- hash: 58364ab0b3
- status: draft
- report: addr-reassoc-address-taken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether `base` holds the same value at the outer op as at the producer: non-vreg yes; address-taken no; TEMP with at most one total definition; PARAM no instruction defines.

**Needs.**  1. A TEMP with one definition is not redefined in a loop between producer and outer op.
2. A PARAM is not written by any instruction, including asm outputs and calls.
3. Address-taken variables are excluded.
4. Every other vreg kind (VAR, etc.) is refused.

**Checked by.**  1. line 107 (ssa_opt_def_total counts phi defs). 2. lines 110-117 scan dests (non-lval) of every instruction. 3. line 102. 4. line 120 default.

**Tried.**  b1.c: `+r`(p) asm output on a param between producer and outer op: reached line 116 (returned 0), same. e1.c: redefinition by assignment, in loop, across branch, via phi: same.

**Open.**  A TEMP read before its single def in a loop (uninitialised first iteration) is UB in C so not tried. The known address-taken param report is closed by line 102.

## `reassoc_add_cancel`

- hash: 303a299368
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites `(a+c)+(a-c)` and orderings (two single-use TEMP ADD/SUB-by-constant producers of the same base) to `a+a`.

**Needs.**  1. Both producers are single-def single-use TEMPs, no barrel shift.
2. Same base vreg, non-lval, unchanged at the outer op.
3. Constants cancel exactly.
4. Types agree so a+a equals the original sum.
5. Use counts are updated after the rewrite.

**Checked by.**  1. lines 209-222. 2. lines 233-241. 3. line 240. 4. line 242 (btype only; signedness is irrelevant mod 2^32). 5. lines 245-247.

**Tried.**  e1.c: k1..k8 with unsigned, 0x80000000, base reassigned between, loop carried, branch redefinition, signed: all 21 lines ran, same. f1.c 64-bit: guards stop it.

**Open.**  Narrow bases (char) not exercised: casts are separate ops.

## `reassoc_only_address_uses`

- hash: cae174197a
- status: draft
- report: addr-reassoc-address-taken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says every use of vr besides `skip` is an address use in the same block after the def, collecting the last use index.

**Needs.**  1. Uses are in the producer's block, after the def.
2. Each other use dereferences vr (lval, not local) or is a constant-offset indexed access with vr as base only.
3. No MLA/MAC reads vr as value.
4. use_count >= 2 (single-use handled by reassoc_bin).

**Checked by.**  1. lines 261-263, 271-272. 2. lines 276-293. 3. line 294. 4. line 259.

**Tried.**  d1.c: pointer-bumping loops (jpeg pattern, swapped pointers, two-level chains): 22 of 37 lines ran, same.

**Open.**  Lines 273-274, 277-282 (indexed forms) and 294-297 not reached; the phi-overlap logic in the caller (reassoc_addr_chain) was only exercised by d1.c, not found wrong.

## `reassoc_addsub_dispatch`

- hash: 6de5276ff9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tries symref_def, then reassoc_bin, then reassoc_addr_chain, returning the first nonzero.

**Needs.**  none beyond the types

**Checked by.**  none: the order only matters for which rewrite fires; each is self-guarded.

**Tried.**  none

**Open.**  nothing

## `reassoc_add_dispatch`

- hash: 30cac83cdf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tries add_cancel first then the add/sub dispatch.

**Needs.**  none beyond the types

**Checked by.**  none: order does not affect correctness.

**Tried.**  none

**Open.**  nothing

## `ssa_opt_reassoc`

- hash: f8221b3d56
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the reassoc generator table over all instructions.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing
