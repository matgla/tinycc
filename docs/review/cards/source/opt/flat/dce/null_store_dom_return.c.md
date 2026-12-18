# source/opt/flat/dce/null_store_dom_return.c

## `tcc_ir_opt_null_store_dom_return`

- hash: b6da638825
- status: draft
- report: null-store-dom-return-linear-zero-tracking.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  At -O2+, if a STORE through a pointer known to be NULL (immediate 0, or a vreg assigned 0 earlier in index order) dominates every return/exit, the whole body is NOPed to a bare `bx lr`.

**Needs.**
1. The store's address is zero on every path that reaches it, not only on the linear predecessor path.
2. The store really executes before any observable effect that is removed (calls/volatile/asm end or abort the scan).
3. The store's block dominates every RETURNVOID and every CFG leaf.
4. A tracked VAR is not address-taken (writes through pointers).
5. A temp/var overwritten between the zero assignment and the store clears the fact.
6. No volatile access, asm, setjmp/longjmp, ijump, non-void return anywhere in the function.
7. Vreg positions beyond the bitmap sizes are not mis-indexed (NSDR_MAX_TEMP/VAR).

**Checked by.**
1. NOTHING (lines 211-248 update linearly; no join handling; 269-306 check only dominance of returns)
2. 255-258 stop at call/jump/return/switch; JUMPIF not a stop but dominance 292/304 covers exits
3. 281-306
4. 121-135, 153-154, 197-198
5. 232-245 (every dest def sets or clears)
6. 57-98
7. 124, 134, 148, 153, 189, 197 bounds tests (out of range: not tracked, safe)

**Tried.**
1. out/b1.c, out/a1.c, out/b2.c: hit, `if(!c) p=0; *p=7;` collapses at -O2/-Os; report null-store-dom-return-linear-zero-tracking.md
4. out/a2.c: same (code ran 65/132 lines, address-taken part not reached); not attacked further.

**Open.**  Condition 4 (address-taken var, only via local non-lval operand or LEA) and 7 not attacked with programs; a2.c did not trigger the pass. Dominance check of cfg-leaf blocks with asm goto / label-address entries not tried.

## `nsdr_operand_by_slot`

- hash: 6e08bf67e6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial getter: fetches `dest` (`k=0`), `src1` (`k=1`), or `src2` (`k!=0,1`) of `q` into `*out` if `irop_config[q->op]` enables that slot, returning 1 or 0.

**Needs.**  None beyond the types (`k in {0,1,2}` for 3-operand slots; 4th `accum` operands are outside its contract).

**Checked by.**  `null_store_dom_return.c:26-44` and caller `tcc_ir_opt_null_store_dom_return` (`:81, 111`, looping `k = 0..2`).

**Tried.**  `out/p01_rcmp_cgoto.c` (13/13 lines covered, `same`).

**Open.**  Nothing.
