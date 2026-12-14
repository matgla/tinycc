# source/opt/flat/memory/small_memset_to_store.c

## `tcc_ir_opt_small_memset_to_store`

- hash: 7d0c953d75
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  A FUNCCALLVOID to `memset(dst, 0, N)` / `__aeabi_memset(dst, N, 0)` with a constant N of 1..8 (not 7) and `dst` the address of a frame slot becomes one or two `STORE #0` of 8/4/2/1 bytes: the first in the call's quad, the second in the quad of the call's last PARAM; all PARAMs are NOPed. Runs in `ssa:mem_init` at every -O level, -O0 included.

**Needs.**
1. The callee is the C library's memset / `__aeabi_memset`, not another function the program binds to the C name `memset`.
2. The quad is a FUNCCALLVOID of that callee with the three PARAMs of its own call_id, found by index (dst 0; fill 1/size 2, or size 1/fill 2 for aeabi).
3. The fill value is 0 (the whole int, so a fill of 256 is declined, not mis-stored).
4. The size is a constant 1..8 and the 8/4/2/1 split covers exactly N bytes with at most two stores (7 = 4+2+1 must be declined).
5. `dst` is the address of a real frame slot of this function: tag STACKOFF, no vreg behind it (not the spill encoding of a VAR/PARAM), not `is_param` (an incoming-argument slot), not an lvalue.
6. Every chunk stays inside the N bytes (chunk offset = slot offset + running sum, width = chunk size).
7. A 4- or 8-byte store to a slot that is not 4/8-aligned must not become a STRD/LDRD pair (the pass sets no ALIGN/UNDERALIGN hint).
8. For two chunks: a PARAM of this call exists, and nothing between that PARAM's position and the call reads or writes the destination bytes (the second store moves up to the PARAM's place).
9. Only this call's PARAMs are NOPed (nothing of another call that shares its id).
10. The new stores are not volatile accesses of the object and carry no stale flags; the dropped call needs no result (FUNCCALLVOID).
11. The call is declared with memset's three arguments (the pass never looks at the argument count).
12. After the rewrite the later frame passes still treat bytes `slot+4 ..` as part of the same object (the pass does arithmetic on STACKOFF offsets).

**Checked by.**
1. NOTHING that holds. Line 37 -> `ir_opt_helper_table_name` -> purity.c: `ir_opt_sym_is_library_helper` tests only the C name, static/inline, and a `__` prefix. A declaration `void memset(void *, int, __SIZE_TYPE__) __asm__("my_fill");` is not told from the library function.
2. Lines 31, 34-50 (`ir_opt_get_call_param_operand`, call_params.c:16-47: nearest preceding PARAM with the call_id and index).
3. Lines 53-56.
4. Lines 59-63 and 76-107 (line 106-107 declines 7).
5. Line 66 checks tag, `irop_is_local`, `is_lval` only. Vreg and `is_param` are NOTHING (block_copy_init.c:177 does test `vreg >= 0`; this pass does not). In practice only whole local arrays reach the pass as a direct `Addr[StackLoc]` PARAM; struct/scalar locals arrive through a `T <- &V` LEA temp and are skipped.
6. Lines 68, 100-104 (the object holds N bytes in any valid program).
7. NOTHING in this pass; codegen picks STRD only for a slot whose final offset is word-aligned (seen in the disassembly of out/d2.c at -O1: `str.w` pairs at sp+1/sp+5, `strd` at sp+0).
8. Lines 109-126 find the nearest PARAM, but nothing tests the quads between it and the call: NOTHING. It holds because the frontend emits every argument's code before its own PARAM, and nothing sits between the last PARAM and the CALL.
9. Line 129 (`ir_opt_nop_call_params`, call_params.c:89-110, by call_id; it runs before q is rewritten).
10. Lines 132-146 (IROP_AUX_NONVOLATILE set), line 31 (FUNCCALLVOID).
11. NOTHING.
12. NOTHING in this pass (offsets built at lines 133-134, 144-145). It held in every program that ran.

**Tried.**
- 1 (asm label): out/h1.c and out/j1.c, `memset` bound to a function that fills with 0x55; hosts print the filled sums, tcc prints the zeroed ones at every level. judge: "o0" (the pass and mem_inline run at -O0 as well, so -O0 is wrong too, no "hit" is possible). `TCC_DISABLE_PASS=ssa:mem_init` removes the difference for h1.c (array, this pass), `TCC_DISABLE_PASS=mem_inline` removes it for j1.c (struct, mem_inline). Not in docs/bugs/README.md. No NAME.md: the rules want a "hit".
- 5 (vreg, is_param): by-value stack parameters, address-taken scalar parameters, struct locals, members, `&a[k]`, struct copies of parameters (out/a2, a3, b2, b3, c3, i1, with void and standard memset): all reach the pass as a LEA temp, not a direct operand; the pass never saw such a form. Attacked, not guarded, not reachable by what I could build.
- 4 (sizes): out/c1, d1, d2, d3, g1 (3, 5, 6, 8; 7 and 0 declined; fill 256 and swapped aeabi arguments declined), 1-, 2-, 4-byte clears for the mem_inline side: same.
- 7 (alignment): out/d2 disassembled at -O0/-O1/-O2, arrays at odd and word-aligned offsets; out/f1 with frames of 5000 and 70000 bytes: same.
- 8/12 (order, later passes): out/d1, e1, e2 (narrow store at the base offset or inside after the memset, a second overlapping memset, wide zero store followed by narrow stores, reads at every byte), out/d2 (alias pointer from a noinline call), out/k1 (conditional memset, loop, goto back to a label, switch, `({ ...; })` as size argument, memset inside `?:`), out/m1, m2 (two arrays whose lifetimes touch, frame sharing across blocks): all same.
- 9: only one call per id in the programs; no pass that copies a call was found.

**Open.**
- The pass is nearly dead for ordinary C: a plain `memset(b, 0, N);` is a FUNCCALLVAL with no destination at `ssa:mem_init` and is skipped (judge "missed", 9 of 91 lines). It runs only for a void-declared memset or the frontend's own FUNCCALLVOIDs (none for N <= 16 found), so all my coverage used `extern void memset(...)` under `#ifdef __TINYC__`. mem_inline already takes every size whose destination is a LEA temp.
- Reach is thin: the 91 lines ran at 75 of 91; not run: the `n == 0` return, the bail-outs for wrong fill/size/dest, size 7, and the `extra_store_idx < 0` exit (cannot happen: the PARAM list is there).
- 5 (vreg / `is_param` of the dst operand) could be wrong if some pass ever forwards `&V` or `&P` straight into a PARAM; I found none.
- Condition 8 depends on the frontend's emission order; a pass that moves loads to just before a call was not found, and not searched for in the SSA phase.
- x86_64 build not looked at.
