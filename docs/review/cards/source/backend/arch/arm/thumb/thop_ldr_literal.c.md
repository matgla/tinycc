# source/backend/arch/arm/thumb/thop_ldr_literal.c

## `ldr_literal_emit`

- hash: a3f91acd9b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Encodes a 32-bit Thumb-2 `LDR Rt, [PC, #+/-imm12]` instruction when `rt != R_PC` and `imm <= 0xfff`, returning `{size = 0}` otherwise.

**Needs.**
1. `rt` must not be `R_PC` (or `R_SP`, which is UNPREDICTABLE on ARMv8-M).
2. `imm` must fit in 12 unsigned bits (`<= 0xfff`).
3. `a->rn & 1` (`add` flag) must set bit 23 (`U`) to `1` for `+imm12` and `0` for `-imm12`.
4. Paired `TH_LDR_LITERAL` T1 variant must not match when `add == 0` (since 16-bit T1 only supports positive PC offsets).

**Checked by.**
1. Line 35 (`if (rt == R_PC) return {size = 0}`); NOTHING checks `rt == R_SP` (no caller passes `R_SP`).
2. Line 38 (`if (imm <= 0xfff)`).
3. Line 39 (`(0xf85f | ((add & 1) << 7)) << 16`).
4. NOTHING in `TH_LDR_LITERAL` (`thop_ldr_literal.c:47`) checks `add == 1` for T1; all three callers in `arm-thumb-emit.c` (`1999, 2106, 2288`) pass `imm = 0, add = 1`.

**Tried.**
- Exercised in `out/t4_asm_large_frame_param.c`, `out/t12_arm_init_hardfp_cfi.c`, `out/t13_restore_scratch_no_fp_pic.c`, `out/t18_restore_scratch_large_no_fp.c`, `out/t20_restore_scratch_pop_saved1.c`, `out/t26_asm_large_frame_clobber.c` (`same` except `t26` failed on `load_to_reg`; 9/11 lines, only `rt == R_PC` and `imm > 0xfff` defensive returns did not run).

**Open.** Nothing.

## `th_ldr_literal`

- hash: 85aa7d8ffa
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial table-driven wrapper calling `thop_emit_table(&TH_LDR_LITERAL, ...)` (with callers passing `add == 1` so 16-bit T1 matches only forward offsets).

**Needs.** None beyond the types.

**Checked by.** `thop_ldr_literal.c:56`.

**Tried.** Exercised in all `out/` tests (`same`, 2/2 lines).

**Open.** Nothing.
