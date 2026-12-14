# known_bits folds a `CMP;JUMPIF` on stack-slot known bits that survive a label only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `kb_cmp_fold_sign_branch`) · **Reported by:** MiniMax-M4

## Summary

`kb_cmp_fold_sign_branch` (source/opt/flat/scalar/known_bits.c:1763) decides `CMP src1,#0` + `JUMPIF` from the known sign bit of `src1`.  The known bits come from the pass lattice, which `kb_each_pre` (known_bits.c:866-882) resets at every block start that `ir_opt_mark_block_starts` (source/opt/util/block_scan.c:124) marks.  That scan marks the targets of JUMP, JUMPIF, SWITCH_TABLE and INLINE_ASM only.  A label that no direct branch names — one reached only by `goto *p` — is not a block start, so the lattice built on the fall-through path survives into the merge, and the compare is folded with known bits that belong to the other path.

The same programs also hit the known bug [sl-forward-computed-goto-label](sl-forward-computed-goto-label.md), which rewrites the same compare across the same label.  The two are independent: with `TCC_DISABLE_PASS=sl_forward` the wrong output is unchanged (this bug alone), with `TCC_DISABLE_PASS=known_bits` it is still wrong (that bug alone), and with `TCC_DISABLE_PASS=known_bits,sl_forward` both programs are right.

## Reproducer

`out/h1.c` (this directory), -O1, -O2 and -Os:

```c
#include <stdio.h>
#include <limits.h>
int sink;
__attribute__((noinline)) void g(int x) { sink = x; }
__attribute__((noinline)) int f(int x, int sel) {
  struct S { int e; int pad; } s;
  int r = 0;
  void *tbl[2];
  tbl[0] = &&L;
  tbl[1] = &&L;
  if (sel) { s.e = x; goto *tbl[0]; }
  s.e = x | INT_MIN;
L:
  g(x);
  if (s.e < 0) r = 1;
  return r;
}
int main(void) {
  printf("%d\n", f(0, 1));
  printf("%d\n", f(0, 0));
  printf("%d\n", f(-5, 1));
  printf("%d\n", f(7, 0));
  return 0;
}
```

| build | output |
|---|---|
| clang with ASan+UBSan, clang -O2, gcc -O2, tcc -O0 | `0`, `1`, `1`, `1` |
| tcc -O1, -O2, -Os | `1`, `1`, `1`, `1` |
| tcc -O1/-O2/-Os, `TCC_DISABLE_PASS=sl_forward` | `1`, `1`, `1`, `1` (this bug alone) |
| tcc -O1/-O2/-Os, `TCC_DISABLE_PASS=known_bits` | `1`, `1`, `1`, `1` (the known `sl_forward` bug alone) |
| tcc -O1/-O2/-Os, `TCC_DISABLE_PASS=known_bits,sl_forward` | `0`, `1`, `1`, `1` (right) |

`out/h2.c` is the mirror (`s.e = x & INT_MAX`, inputs `f(-5,1) f(-5,0) f(0,1) f(0,0)`): want `1`,`0`,`0`,`0`; tcc -O1/-O2/-Os print `0`,`0`,`0`,`0`; with `known_bits` off `1`,`0`,`1`,`0`; with both passes off right.  `out/g2.c` and `out/g3.c` are the same shape.  `out/h3.c` is the control: the same label reached by a direct `goto L` is judged "same", so only the indirect entry is unguarded.

IR of `f` in `out/h2.c` (`out/h2.dump`, before `known_bits`):

```
0008: IJMP StackLoc[-24]          /* the only way to L */
0009: T2 <-- Addr[StackLoc[-12]]
0010: T3 <-- P0 AND #2147483647
0011: T2***DEREF*** <-- T3 [STORE]
0012: PARAM0[call_0] P0            /* L */
0013: CALL GlobalSym(1589) CALL #1
0014: T4 <-- Addr[StackLoc[-12]]
0015: CMP T4***DEREF***,#0
0016: JMP to 18  if ">=S"
```

after `known_bits`: `0015: NOP`, `0016: JMP to 18` — the branch became unconditional, because slot -12 was last written by `P0 AND #2147483647` (sign known zero) on the fall-through path, while the `IJMP` path arrives with `s.e = x` of unknown sign.

## Root cause

`source/opt/flat/scalar/known_bits.c`: `kb_begin` calls `ir_opt_mark_block_starts` (line 846) and `kb_each_pre` (lines 866-882) starts a new lattice generation at each marked index; `kb_cmp_fold_sign_branch` reads the lattice at line 1773.  `source/opt/util/block_scan.c:124` (`ir_opt_mark_block_starts`) does not look at `TCCIR_OP_IJUMP`, so a label only an indirect jump reaches is not a block start.  The `kb_barrier` for an indirect jump (known_bits.c:1630) drops the stack-slot facts at the IJUMP itself, but the fall-through path re-establishes them afterwards, so nothing is invalidated at the merge.

Missing condition: the known bits `kb_operand` returns at line 1773 must hold for the value `src1` has on every path that reaches the compare, and a path that enters through a label only `goto *p` reaches was never counted.

## Regression lock

`tests/unit/arm/armv8m/test_opt_knownbits.c::test_knownbits_jumpif_after_stack_store_invalidates_merge_slot` pins the same rule for a merge reached by a direct `JUMPIF` (it is guarded); nothing covers a label reached by `IJMP`.

## Likely fix

In `kb_begin` (known_bits.c:846), refuse the pass — or mark every instruction as a block start — when the body has an indirect jump, exactly as `sl_forward.c:4173` and `deref_operand_cse.c:360` already do: `if (ir_opt_fn_features(ir) & IR_FN_IJUMP) return st;` (before `st->active = 1`).  The narrower alternative is to make `ir_opt_mark_block_starts` treat every label note as a block start when `ir_opt_fn_features(ir) & IR_FN_IJUMP` is set, which keeps the pass alive for straight-line functions at the cost of a second place to keep in step with the block scan.  Same family as `entry-store-scan-passes-ijmp.md` and `ra-reload-elim-ignores-label-address.md`.

**Fix complexity:** M
