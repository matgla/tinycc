# source/opt/flat/scalar/add_reassoc.c

## `tcc_ir_opt_add_reassoc`

- hash: aff9e5358f
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites `r = (base +/- c1) +/- c2` to `r = base + (c1+c2)` (or an ASSIGN when the sum is 0), and `symref +/- c` to a symref with a shifted addend.

**Needs.**
1. The instruction is a straight-line continuation of the def: no merge or JUMP/RETURN between def_idx and i.
2. The def found for src1 is the one that reaches i.
3. def_src1 (the inner base) holds the same value at i as at def_idx: no redefinition by an instruction with it as dest in the gap.
4. Likewise no write to it by memory: not by a STORE/CALL/asm/block copy when its address is taken (VAR or PARAM), nor when it is a memory or stack-slot read.
5. Wrapping: c1+c2 fits int32 and the 32-bit sum is the same value modulo 2^32.
6. Signed-overflow facts used by later passes survive: an unsigned inner add is not absorbed into a signed outer one.
7. Operand widths agree (no narrow or 64-bit mix changing the result).
8. Symref case: the addend sum fits int32 and the symbol and flags are kept.

**Checked by.**
1. lines 96-119 (merge bitmap and JUMP/RETURN scan).
2. line 92 (last def before i); line 162-178 for redefinition of the inner base.
3. lines 160-178 (dest-vreg scan, skipped when the def count is single; params count the entry def).
4. lines 156-158 and 180-205 for VAR and for non-vreg reads; PARAM address-taken: NOTHING (line 22 only accepts VAR) -> bug.
5. lines 73, 211, 225 (int32 range checks on the sum).
6. line 137.
7. NOTHING (no btype check of def dest versus q dest; see Tried).
8. lines 68, 73, 225.

**Tried.**
7. a1.c (u8/s8/u16 narrow temps, 64-bit adds, wrapping), c2.c (cancel to 0, 64-bit and unsigned mixes, float cast): all same, but only 68-72 of 134 lines ran.
4 (PARAM). Hit: out/repro_param.c, out/b2.c, out/b3.c (see the report). Struct-by-value params addressed through a field (b3 h) stayed correct.
Also same: d1.c (local arrays, struct fields, volatile, globals, postinc, struct copy, address-taken locals; 76 of 134 lines ran), a3.c, c1.c (symref addends, 85 lines ran).

**Open.**  Lines 221-233 (def ASSIGN of a symref) never ran: symref_prop seems to fold earlier. Lines 207-247 (the rewrite itself) ran only in a few programs, so most
conditions are weakly attacked. Two other bugs found in passing in `ssa:reassoc`, not in this function: `int t = x + 10; if (c) x = 100; int r = t + 5; return r + x;`
(out/b1.c: want `17 116`, tcc -O1 `17 215`; disabling add_reassoc does not change it) and the same store-through-&x program (b2.c) with add_reassoc off. Neither is in docs/bugs; the owner of ssa:reassoc should review them.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; a7203a65ad): `ir_reassoc_var_addr_taken` accepts PARAM as well as VAR. Correct for the reported shape. Residual, unverified: address-taken is still detected only as a LEA src1, while ssa:gvn's fix uses the vreg's addrtaken flag (which also covers nested-function captures); if an address can reach a callee in another operand form, this check would miss it.

## `ir_reassoc_var_addr_taken`

- hash: dedab507c2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `vreg` is a `VAR` or `PARAM` that appears as `src1` of any `TCCIR_OP_LEA` instruction in `ir`, and 0 otherwise.

**Needs.**
1. `ir` is non-NULL and `ir->next_instruction_index` bounds `ir->compact_instructions`.
2. Any `VAR` or `PARAM` whose address can be taken or aliased across a memory-clobbering op in `[def_idx+1, i)` has a `TCCIR_OP_LEA` with `src1_vreg == vreg` in `ir`.
3. Every `VAR`/`PARAM` without a `LEA` (including `volatile` ones or those with non-`LEA` stack aliases) is safe to reassociate across memory-clobbering ops when not redefined by a direct dest.

**Checked by.**
1. `add_reassoc.c:45` (`tcc_ir_opt_add_reassoc` checks `n < 2 || n > 4000` on `ir->next_instruction_index`; `ir != NULL` guaranteed by pipeline caller).
2. `add_reassoc.c:27-35` (scans all `0..n-1` for `q->op == TCCIR_OP_LEA && tcc_ir_op_src1_vreg(ir, q) == vreg`).
3. NOTHING for `is_volatile` or nested-function static-chain capture if a `LEA` were absent; in practice `tccgen` emits `LEA` for captured/frame-aliased locals and `is_lval` loads volatile vars into a `TEMP` first (`add_reassoc.c:160` rejects non-local `is_lval`).

**Tried.**
- `out/t20_reassoc.c` (same; 12/14 lines ran, testing `PARAM` and `VAR` with `&a`/`&v` across `clobber_mem` calls) and `out/t30_cov.c` (same; `TEMP` across call, 11/14 lines).

**Open.**
- Lines 23 (`vreg < 0`) and 26 (`ty != VAR && ty != PARAM`) only partially exercised (`t20`/`t30` hit line 26 via `TEMP`; `vreg < 0` is already filtered by `add_reassoc.c:92,205`).
