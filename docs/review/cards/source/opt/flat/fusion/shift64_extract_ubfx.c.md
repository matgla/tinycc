# source/opt/flat/fusion/shift64_extract_ubfx.c

## `tcc_ir_opt_shift64_extract_ubfx`

- hash: 4fde81e9da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `T = v64 SHR k (k>=32); d = T AND lowmask` (or `d = UBFX T`) into `d = UBFX v64` on the high word (UBFX_HI_HALF) and NOPs the shift.

**Needs.**
1. The consumer takes one contiguous field of width 1..31 with a constant, non-symbol parameter.
2. The consumer's result is a 32-bit value, not a pair and not a store through memory.
3. The consumer reads at least the field's bits of T (T is not read through a narrower, extending operand).
4. The SHR found is the only definition of T that reaches the consumer.
5. The producer is a logical shift, 64-bit, by a constant 32..63, and the field lies inside the high word.
6. The shifted operand is a 64-bit value in the shift itself, not memory behind an lvalue.
7. T has no other reader.
8. v is not written between the shift and the consumer (including by asm outputs, calls, stores).
9. No control-flow edge enters or leaves between the two (including computed goto, switch, asm goto).
10. Every later reader of the UBFX parameter honours UBFX_HI_HALF.
11. Codegen sees v as a 64-bit, non-deref operand; otherwise it silently extracts from the low word.
12. Later passes and the allocator keep v's high word computed and live up to the new reader.

**Checked by.**
1. 78-85, 91-94
2. 101
3. NOTHING
4. 117, with 153 and 166 (nearest textual def; a second def has to come through a jump target)
5. 121, 125, 127-131, 138-139
6. 134
7. 143 (`vreg_def_use.c: tcc_ir_vreg_has_single_use`)
8. 160-163 for IR destinations only; NOTHING for writes that are not an IR dest (inline asm outputs)
9. 153-159, 166 (rely on is_jump_target being set for hidden entries)
10. `arm-thumb-alu.c: tcc_gen_machine_ubfx_mop`, `x86_64-gen.c`, guards in `fold.c`, `narrow.c`, `vrp.c`, `known_ext.c`, `smulxy_fusion.c`; not every UBFX case in the tree was read
11. NOTHING beyond 134 (`arm-thumb-alu.c:1750` falls back without an error)
12. NOTHING

**Tried.**  All judged programs below were "same" (attacked, not guarded).
- 3: casts to signed char / short / unsigned char / unsigned short before a mask (e.c, j.c); the copy ASSIGN they leave makes the pass bail, so the condition was not really exercised.
- 8: v reassigned or incremented after the shift (a.c, e.c, i.c); lines 150-165 never ran. A 64-bit asm output on v (asm_known.c) runs into the open asm report, so it proves nothing here.
- 11: v as a register param, stack param, param live across a call, and expression temps from add/sub/mul/logic/shift/call (a.c, e.c, g.c).
- 12: v from a+b, a<<8, a>>8, 32x32->64 multiply, zero-extension, and/or/xor, soft double multiply (e.c, g.c).

**Open.**
- Weak on two paths: the UBFX-consumer branch (lines 90-94) and the scan of intervening instructions (150-165) never ran in any program. Conditions 8 and 9 are only read, not tested.
- Named variables (`u v = a + b; (v >> 40) & m`) and `unsigned t = v >> 40` do not trigger the rewrite (lvalue operand or intervening ASSIGN), so it mostly fires on params and temps.
- computed goto and switch entries (c.c) never reached the rewrite.
- Met, known: `asm-input-int64-register-value-loses-high-word.md` (out/asm_known.c, o0).

## `u64x_mask_width`

- hash: f6a89bf5c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the bit count of a 32-bit mask if it is a contiguous run of ones from bit 0 (1, 3, 7, ...), else 0.

**Needs.**
1. m == 0 returns 0 (no field).
2. A non-contiguous or non-low mask (m & (m+1) != 0) returns 0.
3. m == 0xFFFFFFFF (m+1 wraps to 0, passes test) returns 32, which the caller must reject, not treat as a width.
4. The result for contiguous masks equals the true width (popcount is exact).

**Checked by.**
1. line 48 (m == 0)
2. line 48 (m & (m + 1))
3. shift64_extract_ubfx.c line 84 in the caller (width > 31 rejected); the function itself returns 32
4. line 50 (tcc.h __builtin_popcount loops over all 32 bits)

**Tried.**  Nothing is NOTHING. Ran out/a.c (masks 0x7FFFFFFF, 0xFFFFFFFF, 0x1, 0xFF, 0x80000000, 0x5, 0x7FF, 0xFFFFFFFE, 0x3FFFFFFF, 0xFFFFF with shifts 32..63): judge "same", 4 of 4 lines ran.

**Open.**  Weak: a 6-line pure function with no state. Whether the caller's rewrite (lines after 140) is sound was not reviewed.

## `u64x_ubfx_params`

- hash: f843549da3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Decodes `(lsb, width)` from a `UBFX` immediate parameter word when `UBFX_HI_HALF` is clear and `width > 0`, returning 0 otherwise.

**Needs.**  none beyond the types (`param` encodes `lsb | (width << 5)`; returning 0 safely skips `shift64_extract_ubfx`).

**Checked by.**  `shift64_extract_ubfx.c:55-62` (trivial bitfield-param getter).

**Tried.**  none (trivial).

**Open.**  none
