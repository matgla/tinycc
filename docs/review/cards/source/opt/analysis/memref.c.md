# source/opt/analysis/memref.c

## `memref_resolve_ptr`

- hash: e8e8828c18
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks a TEMP pointer's def chain through ADD/SUB-imm/ASSIGN/LEA to a global &sym+addend or an own-frame StackLoc and returns the base plus accumulated offset.

**Needs.**
1. The TEMP has exactly one def, or the def found before `before` is the one reaching the use.
2. Every hop is an address-preserving op (ADD/SUB of an immediate, ASSIGN, LEA) with no narrowing.
3. A terminal sym/StackLoc operand is an address (not lval).
4. Chain depth bounded.

**Checked by.**
1. NOTHING in this function: it takes the latest def before `before` by linear order (vreg_def_use.c: tcc_ir_find_defining_instruction). It is safe only because the front end's pointer ternary is LOAD/SELECT (rejected at line 35) until ra_resolve_phis, after mem_ssa.
2. line 35, 40, 43.
3. lines 46, 56 (`!is_lval`).
4. line 27 guard < 32.

**Tried.**  Pointer ternary `*(c ? &a[1] : &b[2]) = v` and the frame variant with a store, then loads of both objects, at all levels (out/t2.c, t3.c): the arms are `LOAD sym`/`SELECT`, line 35 returns 0, 'same'. IR dump shows the two-def ASSIGN form (T5 <-- T6 / T5 <-- T7) only after ra_resolve_phis.

**Open.**  Whether any pass running mem_ssa/memref queries after phi resolution, or a LOAD-of-address rewritten to ASSIGN/LEA before mem_ssa in another mode, could produce a multi-def TEMP; not found.

## `memloc_of`

- hash: 69535f0baa
- status: draft
- report: mem-ssa-fwd-ignores-alias-symbol.md, mem-ssa-fwd-ignores-block-extern.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a memory operand as GLOBAL (sym+off), FRAME (offset), UNKNOWN (unresolved lval pointer) or NONE (not memory), with access size from the btype.

**Needs.**
1. An lval symref names exactly the symref's object+addend.
2. A local StackOff with vreg -1 is an own-frame slot.
3. A TEMP deref resolves via memref_resolve_ptr correctly at at_idx.
4. size matches the real access width (0 = unknown).
5. Distinct Sym means distinct object.

**Checked by.**
1. line 78-87.
2. line 93.
3. line 102-106 (see memref_resolve_ptr).
4. line 74-75: size 0 for STRUCT/FUNC; ranges_overlap then assumes 1 byte, which understates a struct access. Callers (mem_ssa.c) only create stores from STORE ops and forward only 4/8-byte loads.
5. NOTHING (known: mem-ssa-fwd-ignores-alias-symbol.md, mem-ssa-fwd-ignores-block-extern.md).

**Tried.**  Struct assignment between globals/locals (out/t1.c): lowered without STORE of STRUCT btype reaching here, 'same'. memset-to-partial-range (out/t4.c) same.

**Open.**  Is a STRUCT-btype STORE ever produced (size 0 -> 1 byte)? Not found. Alias-symbol class left to the known reports.

## `memloc_of_pointer`

- hash: dfac737399
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a pointer value operand (sym address, StackOff address, or TEMP chain) as GLOBAL/FRAME with offset, else UNKNOWN.

**Needs.**
1. Any symref operand (lval or not) yields the address of that symbol+addend as the base.
2. A STACKOFF local with vreg -1 is an own-frame address.
3. TEMP chains resolve via memref_resolve_ptr.
4. A lval symref here means the pointer value is the loaded content, not the address.

**Checked by.**
1. line 136-147 (callers pass the call argument; a lval symref operand would be the *value* of a global pointer, not its address; call args are passed as values so the caller must hand an address-valued operand).
2. line 151 (does not test is_lval).
3. line 160-164.
4. NOTHING: neither the symref nor the StackOff branch tests is_lval.

**Tried.**  memset/memcpy of &g.b, &x[1], (char*)&g+4 (out/t4.c): 'same'; only the TEMP-chain branch ran from the IPA summary.

**Open.**  A call argument `*gp` (lval symref of a global pointer) passed as destination: tu_func_summary might treat it as address of gp. Not tested, no program written.

## `ranges_overlap`

- hash: b61d0561d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether byte ranges [aoff,aoff+asz) and [boff,boff+bsz) intersect, treating size <=0 as 1 byte.

**Needs.**
1. No int64 overflow.
2. Size 0 (unknown) is conservative.

**Checked by.**
1. Offsets/sizes are small; D.size up to 1<<30 plus offset fits int64.
2. NOTHING: unknown size is treated as 1 byte, not as unbounded, so a size-0 access of wider extent can be judged disjoint from a neighbour (comment claims otherwise).

**Tried.**  Could not get a size-0 operand with a STORE/LOAD to reach it (out/t1.c). v3.c (verifier: `x = G` copied field-wise, then a direct memset/memcpy into another global, into the same element, into the next elements, into the copied field itself; x's fields read and compared): same, 4 of 4 lines ran (reached from tcc_ir_call_may_write's block-copy branch, copy_source_load_fwd). v1.c, v2.c (wide copies, `g = make()`) did not reach it.

**Open.**  Only reached via mem_may_alias, not exercised by any of my programs.

## `mem_may_alias`

- hash: 194f3fabd2
- status: draft
- report: mem-ssa-fwd-ignores-alias-symbol.md, mem-ssa-fwd-ignores-block-extern.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 unless one side is NONE, or both are resolved and provably disjoint by kind, symbol or byte range.

**Needs.**
1. NONE means no memory access.
2. UNKNOWN aliases everything.
3. GLOBAL and FRAME are disjoint (no escaped-frame pointer stored in a global resolved as GLOBAL).
4. Different Sym means different object.
5. Ranges compare correctly.

**Checked by.**
1. line 197.
2. line 199.
3. line 201 (frame vs. global: sound as resolved kinds come from real addresses).
4. NOTHING (known reports mem-ssa-fwd-ignores-alias-symbol.md, mem-ssa-fwd-ignores-block-extern.md).
5. ranges_overlap.

**Tried.**  Not re-attempted: alias/extern programs are the open reports. v3.c (verifier, see ranges_overlap): same, 9 of 12 lines ran (the GLOBAL range compare at 207; 198-200 and the FRAME compare at 210 not reached). Its only default caller is tcc_ir_call_may_write (tu_func_summary.c:449) for a direct block-copy/fill call; mem_ssa.c:293 runs only under TCC_MEM_SSA_FWD.

**Open.**  Whether the predicate and msa_exact_cover agree on size-0 locs.
