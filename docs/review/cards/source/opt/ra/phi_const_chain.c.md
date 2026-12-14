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
