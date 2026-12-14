# lhd_drop_repeated_guards drops a guard that an `asm goto` label enters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `lhd_drop_repeated_guards`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The second `CMP; JUMPIF` of an identical pair is removed when no jump target lies between the two. The `joined` array counts only
JUMP/JUMPIF destinations and switch tables, not `asm goto` targets. An `asm goto` that enters between the two guards has not run the
first one, so the second test is lost. This is not [lhd-asm-goto-label-on-backedge](lhd-asm-goto-label-on-backedge.md): that one is
`lhd_try_backedge` moving a label on a back-edge; here no label is on a back-edge (the loop only gets the function past
`tcc_ir_cfg_flat_has_backedge`).

## Reproducer

`/home/mateusz/.cache/tinycc-review/fsec/sonnet55/loop_bottom_test__lhd_drop_repeated_guards/out/ag.c`

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x, int y, int n)
{
  int r = 0;
  for (int i = 0; i < n; i++)
    r += i;
  if (y) {
    x = 0;
#ifdef __arm__
    __asm__ goto("b %l[mid]" : : : : mid);
#else
    goto mid;
#endif
  }
  if (x == 0)
    goto out;
mid:
  if (x == 0)
    goto out;
  r += 100;
out:
  return r;
}
int main(void)
{
  printf("%d\n", f(1, 1, 4));
  printf("%d\n", f(1, 0, 4));
  printf("%d\n", f(0, 0, 4));
  return 0;
}
```

| build | output |
|---|---|
| hosts, tcc -O0 | `6 106 6` |
| tcc -O1, -O2, -Os | `106 106 6` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:loop_header_dup` | `6 106 6` (right) |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:loop_bottom_test` | `106 106 6` (still wrong) |

Run on QEMU (mps2-an505, `tcc_run`); judge verdict `hit`. The IR after `ssa:loop_header_dup` (-O1, `out/ag.dump`) keeps the
first `CMP P0,#0; JMP to 21 if "=="` (0014-0015) and has NOPs in place of the second pair (0016-0019); the `asm goto`
(0013) enters at 0017 in the IR before the pass.

## Root cause

`source/opt/ssa/loop/loop_bottom_test.c: lhd_drop_repeated_guards`, lines 1119-1138 (building `joined`). `ssa_opt_loop_header_dup`
(line 1204) refuses label addresses and IJUMP, but not `ir->func_has_asm_goto`.

Pass: `ssa:loop_header_dup` (disabling it fixes the program).

Missing condition: no `asm goto` target may lie after the first CMP's JUMPIF, up to and including the second JUMPIF.

## Regression lock
none

## Likely fix

Mark every `tcc_ir_asm_goto_target` of each inline asm instruction in `joined`, or return early on `ir->func_has_asm_goto` in `ssa_opt_loop_header_dup` (that one check would also fix
lhd-asm-goto-label-on-backedge.md).

**Fix complexity:** S
