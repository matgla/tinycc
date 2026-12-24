# source/opt/ra/phi_const_chain.c

## `ra_fold_phi_const_chain`

- hash: eb07189617
- status: draft
- report: fold-phi-const-chain-ignores-side-exit.md
- by: Claude Opus 5.5, 2026-12-03
- kind: rewrites

**Says.** `T <- const; ...; phi <- T` with T read nowhere else may become `phi <- const` at T's place.

**Needs.**
1. The constant means the same at both places and widths.
2. T has one definition and one use.
3. Every path from the definition comes to the copy, or never reads the phi again.
4. Nothing between the two reads or writes the phi, in any operand.

**Checked by.**
1. 148-171.
2. 134-136, counted at 67-114. A STORE address and the accumulator of an MLA are counted there.
3. NOTHING: 174-178 look at jump targets (ways in), not at branches (ways out). See the report.
4. 181-195, but not for the phi as the address of a STORE or as an MLA accumulator: NOTHING.

**Tried.** 4, MLA and store address: right. The constant stood behind the MLA already, and the address of a global came as a LOAD, which 146 refuses.

**Open.** The fourth operand of SELECT, UMAAL and FMA in 2 and 4; `asm` operands; who else runs between `ra_resolve_phis` and this function.

## `pcc_imm_fits`

- hash: d7eb8cd308
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns whether a 32-bit immediate's signed value `k` fits in an integer type `(bt, is_unsigned)` without changing its bit representation.

**Needs.**
1. `imm` is an `IROP_TAG_IMM32` without `is_lval`, `irop_is_sym`, or `is_complex`, so `(int32_t)irop_get_imm64_ex(ir, imm)` extracts its exact 32-bit integer value.
2. `bt` is a scalar integer width (`IROP_BTYPE_INT8`, `INT16`, or `INT32`); non-scalar/64-bit/float btypes return `0`.
3. For 8-bit and 16-bit types, `k` lies in `[0, 2^bits)` when `is_unsigned`, else `[-2^(bits-1), 2^(bits-1))`.
4. For `IROP_BTYPE_INT32`, any 32-bit immediate `k` represents the same 32-bit register image regardless of `is_unsigned`.

**Checked by.**
1. Caller `ra_fold_phi_const_chain` (`phi_const_chain.c:150, 164`: `!def_src.is_lval` and `dtag == IROP_TAG_IMM32`); `!irop_is_sym` and `!is_complex` are **NOTHING** inside `pcc_imm_fits` (guaranteed by `IROP_TAG_IMM32` representation).
2. `29-31` (`bits == 0` returns `0`).
3. `34-35` (`is_unsigned ? k >= 0 && k < (1LL << bits) : k >= -(1LL << (bits - 1)) && k < (1LL << (bits - 1))`).
4. `32-33` (`if (bits == 32) return 1;` — treats signed/unsigned 32-bit bit patterns as identical register images).

**Tried.**
- `p3_pcc_imm.c`, `p15_bt_pcc_extra.c` (all `same`): tested `switch` arms assigning boundary values (`-128`, `-1`, `0`, `127`, `128`, `200`, `255`, `-32768`, `32767`, `32768`, `65535`) to `uint8_t`, `int8_t`, `uint16_t`, `int16_t`, `int`, and `long long`; no miscompile observed.

**Open.**
Open report `fold-phi-const-chain-ignores-side-exit.md` is in `ra_fold_phi_const_chain` (`phi_const_chain.c:174-195`), not in `pcc_imm_fits`. Line `31` (`!bits`) did not run because `ra_fold_phi_const_chain` only reaches `pcc_imm_fits` when `u_dest_bt == def_dest_bt` and `def_src` is `IROP_TAG_IMM32`.
