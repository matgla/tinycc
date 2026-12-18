# source/opt/flat/dce/const_return_uninit_elide.c

## `tcc_ir_opt_const_return_uninit_elide`

- hash: dae34fdfd5
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  At -O2, post register allocation: if every RETURNVALUE returns the same constant and the straight-line entry prefix reads a never-written
stack slot or a never-written, non-address-taken VAR before any observable op, the whole body is replaced by that one `RETURNVALUE #c` (UB poisons all paths).

**Needs.**
1. Every path returns the same constant of the same tag and btype (all RETURNVALUEs; no RETURNVOID, no other exit such as IJUMP/longjmp/asm).
2. The "uninit" read really executes: it lies in the straight-line prefix from instruction 0 up to the first JUMP/JUMPIF/RETURN, with no branch in between.
3. The read is really of an indeterminate value: no earlier or later write, by any path, to the bytes read (exact slot offset, not an overlapping wider/narrower write).
4. The slot/VAR cannot be written through a pointer, asm, call or setjmp (no address of it, no asm, no call that could write it).
5. The read is a UB read, not a speculated one that the source performs only conditionally (SELECT arm, hoisted compute) and not a read of a param / spilled vreg.
6. No observable effect (store, call, volatile access, block copy, prefetch) executes before the read, since the rewrite drops all of them.
7. The rewrite leaves no stale state (param allocations, body regs, other passes' bookkeeping).

**Checked by.**
1. Lines 92-110 (imm tags only, equal value/tag/btype), 71-91 (bail ops incl. RETURNVOID); calls that never return are not an issue (they bail in 6 when before the read).
2. Lines 301-303 (prefix ends at JUMP/JUMPIF/RETURN); fall-through into jump targets is deliberate (line 202-203), valid since the prefix is the first execution.
3. Lines 111-143 and 233 for STACKOFF: the offset is looked up in an inventory of all STORE/dest offsets of the WHOLE function (not only earlier ones); only an exact offset match counts. Partial overlap (wider write, narrower read at another offset) is NOTHING.
4. Lines 167-168 (any non-lval local STACKOFF returns 0), 188-196 (LEA), 71-91 (asm, setjmp), 182-183 + 259 (VAR address taken); calls before the read: 276-286.
5. Lines 227 (is_param skip), 230 (vreg>=0 skip). A speculated read (SELECT / hoisted pure compute reading a slot or VAR) is NOTHING: nothing in the pass looks at it.
6. Lines 271-289.
7. Lines 317-333.

**Tried.**
- 3 (overlap): union {long long; int[2]}, union {int; short[2]}, struct copies, union {double; int[2]}, union of 2 long long arrays: SRA turns them into temps, or the prefix is cut by a JUMPIF before the read (p1, p2, m1-m3, j1-j4, i1-i4, h1-h3, k1-k4, u1): "same".
- 5 (speculated read): loops with `(i>0) ? x + 1 : a` where x is uninit on the first iteration: the select compute reads x in the prefix at the IR level (v1, v4, n3 show `T0 <-- V0 ADD #1` / `StackLoc ADD #1` + SELECT before SSA), but after SSA x is a TEMP, not a VAR, and the memory case n3 has its offset stored later in the function (inventory is whole-function), so the pass never fires: "same" (v1, v4, n3, l1-l3, s1-s3, w1).
- struct params by value (f1-f5 in sp1): is_param skip works: "same".
- Pass fired (lines 317-324 ran) in none of 40 of my programs; every valid program is "same".

**Open.**  Weak: the pass fires almost only on invalid programs; I did not get any valid program past line 316.
Conditions 3 and 5 stay unguarded in the source (exact-offset match; speculated reads), but I found no reachable shape: it needs a memory-resident (not SRA'd, not SSA-promoted) slot whose speculated/narrow read sits before any branch and whose write has a different start offset or comes later; the double-union shape (j3, i1) has the branch first. Not reviewed: the SSA/pre-RA ordering that decides whether VARs survive to this point (the pass runs in run_post_alloc_passes, after tcc_ir_ssa_regalloc); hitting needs a non-promoted VAR (store-only global, see ssa_var_promotable) read speculatively, not tried beyond n-series.

## `crue_offset_present`

- hash: 133245d2e1
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial helper: returns 1 if `off` appears in `offs[0..n-1]`, else 0.

**Needs.**  None beyond the types (`n >= 0` and `offs` holds at least `n` elements).

**Checked by.**  Caller `tcc_ir_opt_const_return_uninit_elide` (`const_return_uninit_elide.c:51-52, 136-140`) bounds `0 <= n_store_offsets <= CRUE_MAX_STORE_OFFSETS` (512).

**Tried.**  `out/p07_alloca_nop_cgoto.c` (4/5 lines covered, `same`).

**Open.**  Nothing.
