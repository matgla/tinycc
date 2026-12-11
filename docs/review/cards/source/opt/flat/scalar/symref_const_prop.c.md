# source/opt/flat/scalar/symref_const_prop.c

## `tcc_ir_opt_symref_const_prop`

- hash: 45f406a92d
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Inside one basic block it replaces each read of a TEMP that was set by `ASSIGN T <- &S+addend` (src1/src2 of any op except jumps, returns and calls) by a SYMREF operand naming S+addend, keeping the use's lval, btype, sign, complex, struct and aux bits.

**Needs.**
1. Between the ASSIGN and the use no other instruction writes T (every writer of T is seen).
2. No edge enters the block between the ASSIGN and the use: jump and branch targets, switch-table targets and `asm goto` labels start a new region.
3. No other entry between them either: a label that only `goto *p` reaches, the second return of `setjmp`.
4. The ASSIGN source is an address (SYMREF, not an lvalue), so T holds `&S+addend` and not memory read through it.
5. The replacement reads the same thing as the use did: same is_lval, btype (width and sign), complex flag, struct ctype, and the aux bits (volatile, alignment).
6. Whatever consumes the new operand keeps the btype it carries: a narrow btype is the store width of a STORE_INDEXED value, and a later pass must not widen it.
7. Every op and slot that is rewritten (shifts, MUL/DIV, CMP, SELECT, ZEXT, call arguments, 64-bit ops, switch index) accepts a SYMREF where a vreg was; a SYMREF that was a STRUCT keeps its 16-bit symref index.
8. A write through `T***DEREF***` (STORE dest) is not taken for a write of T, and a store through T is not taken for a new value of T.

**Checked by.**
1. Lines 136-159: the dest of every op with a dest that is a TEMP either records a fresh ASSIGN (146-153) or kills the entry (157-158). Multi-def TEMPs (ternary arms) are separated by the jump and the join. Line 158 never ran in any program.
2. Lines 68-69 (`ir_opt_mark_block_starts`, `opt/util/block_scan.c`: JUMP, JUMPIF, SWITCH_TABLE, asm goto targets), 75-80 (every jump and return clears the map), 81-85 (calls clear it).
3. NOTHING.
4. Line 146 (`irop_is_sym(src1) && !src1.is_lval`).
5. Lines 109-126 (btype, struct, sign, complex and aux copied; aux only for an lval). The ASSIGN's own dest btype is never compared (the `map[pos].btype` of line 151 is never read).
6. NOTHING. Hit: report `local-addr-cse-narrow-store-value-widened.md`. The pass keeps the TEMP use's btype (INT8/INT16 for a narrow STORE value); `ssa:local_addr_cse` and `ssa:loop_addr_hoist` then widen it. Plain C reaches the same fault without this pass.
7. Lines 75-80 and 83 keep control ops and call operands out; line 110 guards the struct index at 15 bits. The rest: NOTHING in this function.
8. Lines 136-142 and 157-158: any dest write that is not a fresh ASSIGN kills the entry, so a STORE through T only costs the entry.

**Tried.**
- 3: `out/u2.c` (`setjmp`/`longjmp` with const-pointer TEMPs live over the call; computed goto through a `static void *const` table with const pointers read before and after the labels): same at all levels. For a TEMP with one definition the replacement is right wherever it is defined, so only a multi-def TEMP could break it; I found no source of one in the same block (ternary results are split by JUMP and join).
- 7: `out/p1.c`..`p4.c`, `p6.c`, `p8.c` (loads and stores through const pointers of char/short/int/double/`_Complex double`/volatile/struct, by-value struct and many-argument calls, ternary of const pointers), `out/q1.c`, `q2.c` (narrow and 64-bit casts of the address: SHL/SHR, ZEXT), `out/s1.c`, `s2.c`, `s3.c` (a symref operand in SHL, SHR, SAR, MUL, DIV, UDIV, MOD, SUB, RSB, AND/OR/XOR, CMP (also two symrefs), SELECT, UMULL, SMULL, CLZ, CTZ, BSWAP, popcount, float and double conversions, each checked against the same value passed in as a parameter): same. `out/t1.c` was dumped: a `switch` on the address is not rewritten, since the JUMPIF before SWITCH_TABLE clears the map. Programs `out/p5.c`, `p7.c` and `r1.c`..`r3.c` never reached the rewrite (the address went through a VAR or a folded compare), so they prove nothing.

**Open.**
- Line 158 (a tracked TEMP written again in the same region) and line 111 (struct use with pool index above 32767) never ran in any program; line 149 (a STRUCT-typed ASSIGN source) never ran either. Condition 1 for a multi-def TEMP is attacked only by reading, not by a run.
- Condition 3: no `goto *p` or `setjmp` program made the pass rewrite across a label; the argument that it cannot matter rests on every TEMP having one definition, which I did not prove for all frontend paths (a ternary result TEMP has two).
- The pass has no guard like `cpt_propagate_src2`'s for a barrel-shift-annotated src2, nor one for SWITCH_TABLE or for the ops `const_prop_tmp` excludes. It runs before the fusion passes, so I believe neither can occur, but I did not check that no earlier pass creates the annotation.
- ASM_INPUT operands (inline asm with a const pointer input): my one program (`out/p7.c`) did not make the pass fire.
- `ssa:global_addr_hoist` (line 413 of `opt/ssa/memory/global_addr_hoist.c`) has the same widening line as the two demonstrated; I did not reach it.
- x86_64 build not looked at. About 30 programs went through the judge.
- 2026-12-04 (Claude Opus 5.5): the bug Sonnet found here is in ssa:local_addr_cse / ssa:loop_addr_hoist, not in this function: local-addr-cse-narrow-store-value-widened.md.
