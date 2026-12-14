# const_prop_tmp carries a VAR constant over a label that only `goto *p` jumps back to

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `vt_handle_compare`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A VAR set to a constant before a label keeps that constant in the compare after the label, although the loop closed by
`goto *p` writes another value. The constant here comes from `value_tracking` folding `__aeabi_f2iz` into `V <-- #1`.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  static void *t[2];
  float a = 1.5f;
  int x, k = 0;
  t[0] = &&L;
  t[1] = &&E;
  x = a;
L:
  if (x == 1) k += 10; else k += 1;
  x = n + 5;
  n--;
  goto *t[n <= 0];
E:
  return k;
}
int main(void)
{
  printf("%d\n", f(3));
  return 0;
}
```

| build | output |
|---|---|
| host clang / gcc, tcc -O0 | 12 |
| tcc -O1, -O2, -Os | **30** |

IR: `value_tracking` makes `V1 <-- #1 [ASSIGN]`; in the next round `const_prop_tmp` turns `CMP V1,#1` at the label into
`CMP #1,#1`. With `const_prop_tmp` disabled, `ssa:const_prop_tmp` does the same. With
`TCC_DISABLE_PASS=const_prop_tmp,ssa:const_prop_tmp` the output is right.

## Root cause

Pass: `const_prop_tmp` and `ssa:const_prop_tmp` (the SSA pass runs the same core, `source/opt/ssa/scalar/cprop.c:1309`). Disabling only `const_prop_tmp` still prints 30; disabling both prints 12 at -O1 and -O2. `TCC_DISABLE_PASS=value_tracking` also prints 12, but only because no constant is then made: the `x = 1` fold before the label is right.

`source/opt/util/block_scan.c:124` `ir_opt_mark_block_starts` marks targets of JUMP, JUMPIF, SWITCH_TABLE and asm goto
only. `source/opt/flat/scalar/const_prop_tmp.c` `tcc_ir_opt_const_prop_tmp_core` (calls it at line 604) starts a new generation only at those
marks (and after block-ending ops), so `var_info` survives into a label reached by IJUMP.

Missing condition: a VAR fact used at an instruction must hold on every entry to it, including through `goto *p`.

Same helper as [known-bits-ignores-computed-goto-label](known-bits-ignores-computed-goto-label.md); a different pass with its own fix site. The value_tracking reports of the same 2026-12-08 run (`vt_analyze` merge points) are a third pass of the family.

## Regression lock

None.

## Likely fix

In `tcc_ir_opt_const_prop_tmp_core`, drop VAR tracking when the function has an IJUMP, or make
`ir_opt_mark_block_starts` mark address-taken labels (fixes its other users too).

**Fix complexity:** S
