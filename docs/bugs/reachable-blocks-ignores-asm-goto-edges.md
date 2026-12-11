# ssa_opt_compute_reachable_blocks treats an `asm goto` as fall-through only, so load_cse forwards a global across a block that only the asm goto enters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `ssa_opt_compute_reachable_blocks`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ssa_opt_compute_reachable_blocks` (source/opt/ssa/cfg/branch.c:104) follows JUMP, JUMPIF, returns and
IJUMP/SWITCH_TABLE, but an `INLINE_ASM` that has asm-goto targets falls into the final `else` (line 172) and
pushes only the fall-through block. The label blocks the asm goto enters are marked unreachable, although the CFG
(source/ir/cfg.c:87) has the edges. `ssa_opt_load_cse` passes this array to `gload_process_block`, which skips
unreachable predecessors (load_cse.c:1510). A join whose only other predecessor is such a label block keeps
the state of its dominator, so a store the label block makes is not seen.

## Reproducer
`out/ag10.c` (ARM inline asm, so output stated by `// expect:`):

```c
int g;
__attribute__((noinline)) int f(int a, int c, int k)
{
  g = k + 10;
  if (c) {
    asm goto("cmp %0, #5\n\tbeq %l[L]" : : "r"(a) : "cc" : L);
    return 0;
  L:
    g = 100 + a;
  }
  return g;
}
// f(1,0,3) f(5,1,3) f(1,1,3)
```
| build | output |
|---|---|
| expected (`// expect`; hand-checked) | 13 105 0 |
| tcc -O0 | 13 105 0 |
| tcc -O1 / -O2 / -Os | 13 13 0 |
| tcc -O1 / -O2 / -Os, `TCC_DISABLE_PASS=ssa:load_cse,ssa:guard_collapse` | 13 105 0 |

Judge: `hit ag10.c {"want": "13\n105\n0\n", "got": {"O1": "13\n13\n0\n", ...}}`.
`ssa:guard_collapse` calls `ssa_opt_load_cse` itself (guard_collapse.c:34), so disabling `ssa:load_cse` alone does not
fix it; with only `ssa:load_cse` off the same rewrite shows up after `ssa:guard_collapse`.
IR at -O1 (`-dump-ir-passes=all`): the block of `g = 100 + a` (B4, 0009-0010) has the asm block B1 as its only pred;
the join B5 (`0011: T3 <-- GlobalSym DEREF [LOAD]`) has preds B0, B4. After `ssa:load_cse` 0011 is
`T3 <-- T0 [ASSIGN]` (the first store's value): the load was forwarded over the store in the label block.

## Root cause
Pass: ssa:load_cse (also run inside ssa:guard_collapse); the defect is in its helper.
source/opt/ssa/cfg/branch.c:153-174, ssa_opt_compute_reachable_blocks: no case for `TCCIR_OP_INLINE_ASM` with
`tcc_ir_asm_goto_target(ir, q, 0) >= 0`. Missing condition: every edge the CFG has (asm-goto targets included)
must be followed, or the function must return all-reachable when `ir->func_has_asm_goto`.

## Regression lock
none.

## Likely fix
Add a branch: for INLINE_ASM with an asm-goto target, push each `tcc_ir_asm_goto_target(ir, q, k)` block and the
fall-through. (Or push all `bb->succs` as for IJUMP; cfg.c:87-92 builds exactly those edges.) The other user,
branch.c:188, gets the same fix.

**Fix complexity:** S
