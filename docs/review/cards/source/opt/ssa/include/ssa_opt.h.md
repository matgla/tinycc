# source/opt/ssa/include/ssa_opt.h

## `ssa_opt_def_total`

- hash: e31a38aadb
- status: draft
- report: mla-fuse-ssa-mul-result-two-defs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns def_count + 1 if the vreg has a phi def (def_phi_block >= 0), 0 for a NULL info: the number of definitions, phi included.

**Needs.**
1. vi->def_count equals the number of instructions that define the vreg (use_def.c build_chains).
2. At most one phi has the vreg as dest (def_phi_block holds a single block id; a second phi is not counted).
3. The info is current: def_count / def_phi_block are rebuilt or updated after transforms that add, remove or clone defs or phis.
4. Vregs without info (PARAM, VAR, beyond vinfo_cap) are not read as "zero defs"; the NULL answer 0 means unknown, not undefined.
5. Callers that need "exactly one def" use == 1 and not def_count (the MLA fuse caller misses this: known report).

**Checked by.**
1. use_def.c: ssa_opt_build_chains (++ per quad passing ssa_opt_quad_defines_value, lines 146-150).
2. NOTHING for later phis in other blocks: ssa.c:845 gives each phi a fresh temp at construction, which makes it hold then; later passes that copy phis are not checked.
3. NOTHING (vinfo is built once in tcc_ir_ssa_opt_init; ssa_opt_vinfo_grow zero-inits new entries to def_instr -1, def_count 0; no per-transform update seen).
4. NOTHING: NULL returns 0, which callers (phi.c:42 `<= 1`, ssa_opt_arm.c:48) read as single-def or none; arm.c:48 guards only with `vi &&`, phi.c:42 only with the TEMP type check at line 39.
5. Callers: dup_diamond.c:128, phi.c:60 and ssa_opt_arm.c:1555 use == 1 / != 1 (verifier: 1514 was a wrong line, arm_indexed_disp_ok). The MLA fuse caller is the open report.

**Tried.**
- 2: not tried beyond reading ssa.c:845 (fresh dest per phi).
- 3: out/a1.c, out/a2.c: in-place redefinitions of a phi-defined variable plus a multiplied temp used in two arms and loops: same at all levels (3 of 4 lines ran; line 52, the NULL return, did not).

**Open.**  Weak: the function is 4 lines and the real risk is staleness of the counts after transforms (3) and phi dest duplication by cloning passes (2); I did not find a program that exercises either. Only 2 programs were run. Callers' own conditions not reviewed.
