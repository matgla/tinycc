# source/opt/ssa/dce/temp_worklist.c

## `dce_temp_worklist`

- hash: 5f944a12be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  NOPs every instruction whose TEMP result has no uses (and has no side effect), then cascades to the operands that became unused; returns the number removed.

**Needs.**
1. use_count of a temp counts every reader: src1, src2, MLA accumulator, a STORE lval dest, phi operands.
2. def_instr is the (last) definition of exactly this temp (stale/zero-filled vinfo must not kill another instruction).
3. Volatile accesses (reads and writes) are never removed.
4. Ops with side effects (calls, stores, atomics, flag/mem writers) are never removed, except a non-lval STORE and pure/readonly library helper calls.
5. A pure helper name means the library function, not a user function of this unit.
6. Removing a FUNCCALLVAL leaves no orphan FUNCPARAMVAL that a later call would pick up.
7. Operand reads other than src1/src2/MLA accum (UMAAL/FMA/SMLA accum, indexed op 4th slot) are counted if the op exists at this time.
8. The worklist cannot overflow (cap = vinfo_cap; each temp pushed once).
9. Multi-def temps (def_count > 1): only the last def is considered, and only if no use exists at all.

**Checked by.**
1. use_def.c: ssa_opt_scan_instr_uses (src1, src2, MLA accum, STORE dest lval), phi uses in ssa_opt_build_chains; line 35 rechecks use_count.
2. 35, 44-46 (dest vreg must equal this temp); use_def.c: ssa_opt_vinfo_grow.
3. 59 (instr_access_is_volatile); 48-55 is unreachable for VAR/PARAM dest because 44-46 already requires a TEMP dest.
4. 61-78.
5. 71 via ir_opt_helper_table_name (purity.c: ir_opt_sym_is_library_helper).
6. NOTHING in this function (orphan_params pass only runs in ssa_opt_dce at O>=1, not at -O0 or in dce_light).
7. NOTHING (only MLA handled at 90; the other accum ops are made after SSA by ra:* passes, so not an issue today).
8. 101 (wl_count < cap) and each temp is pushed at most once.
9. 25-28 only the last def; no line for earlier defs (harmless: they stay).

**Tried.**
- a1.c atomics/strcpy/memcpy/asm with unused results: same.
- a2.c unused calls, struct/long long returns, indirect calls, volatile deref statements, dead arithmetic: same.
- a3.c setjmp/longjmp, isnan, casts, bswap/popcount, str* builtins unused: same.
- a4.c volatile bitfield/struct/long long/double reads as statements and comma exprs: same.
- a5.c, b2.c dead arithmetic/64-bit/float/MLA-shaped chains: same.
- b1.c all store forms through computed pointers (struct, bitfield, indexed, postinc): same.
- b3.c nested functions (static chain) with unused results; b4.c setjmp with volatile locals: same.
- c1.c-c3.c dead pure helper calls (isnan, soft-float, str*) followed by a call with args, looking for orphan FUNCPARAMVAL: same, but the kill path (74) never ran - the calls are removed before this pass.

**Open.**
- Lines 52-54 (VAR/PARAM volatile dest) are dead code; 63-77 killable-call path (74) never ran in any program, so condition 6 is unverified. 91 (MLA accumulator use) ran only in b2.c (judge coverage; verifier correction).
- Volatile reads cannot be observed in the judge (no side-effecting MMIO), so condition 3 was only exercised for crashes, not for removal.
- Weak: the function hardly reaches its interesting paths; no bug found.

