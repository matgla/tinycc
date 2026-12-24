# source/backend/arch/arm/thumb/thop_pld.c

## `th_pld_imm`

- hash: 64b2a592fb
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Encodes T32 `PLD`/`PLDW` immediate `[Rn, #imm]` using T1 (`0xf890f000`, `imm >= 0`) or T2 (`0xf810fc00`, `imm < 0`).

**Needs.**
1. `imm` fits in `0..4095` when `imm >= 0` and `-255..-1` when `imm < 0` (`imm != INT_MIN`).
2. `rn` fits in `0..14` (not `R_PC`) and `w` in `0..1`.

**Checked by.**
1. NOTHING — bitfield OR silently wraps `#4096` to `#0` and `#-256` to `0xf810fd00` (`pld [r0]!` / invalid).
2. NOTHING — `arm-thumb-call.c` passes valid GPRs and `w=0, imm=0`; `arm-thumb-asm.c:2873` passes `ops[0].reg, 0, ops[1].e.v` unchecked.

**Tried.**  `out/lea_writeback_pld.c` (`same`, 7/7 lines ran for valid `0, 4095, -255`).

**Open.**  Out-of-range `imm` (`#4096`, `#-256`) and `rn == 15` in inline asm are silently mis-encoded rather than rejected.
