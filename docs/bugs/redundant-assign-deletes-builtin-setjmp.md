# redundant_assign deletes `__builtin_setjmp` when its result variable is assigned again

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `tcc_ir_opt_redundant_var_assign__timed`) · **Reported by:** claude-sonnet-5-5

## Summary

`r = __builtin_setjmp(jb);` is emitted as `V0 <-- GlobalSym SETJMP Addr[StackLoc[-32]]`: the SETJMP defines the VAR `r`
directly. `tcc_ir_opt_redundant_var_assign` takes every instruction with a VAR destination for a plain copy: when the VAR
is written again before any read, it turns the first writer into a NOP. For SETJMP that drops the whole save of the context
(r4-r11, SP, resume address in `jb`), not only the value. The later `__builtin_longjmp(jb, 1)` jumps through a buffer
that was never filled and the program crashes. The sibling pass `dead_var_store_elim` has the right test in the same file
(`ir_op_pure_for_dead_var_dest`, which lists SETJMP); this pass does not call it.

## Reproducer

```c
#include <stdio.h>
static void *jb[5];
__attribute__((noinline)) void jump(void) { __builtin_longjmp(jb, 1); }
__attribute__((noinline)) int f(void)
{
  static volatile int n;
  static volatile int vg = 10;
  int r, t;
  n = 0;
  r = __builtin_setjmp(jb);
  r = vg + 5;
  t = r + 2;
  if (++n < 3)
    jump();
  return n * 100 + t;
}
int main(void)
{
  printf("%d\n", f());
  return 0;
}
```

Program: `~/.cache/tinycc-review/son55/var_store_elim__tcc_ir_opt_redundant_var_assign__timed/out/g3.c`.
Judge verdict `hit`: `317` at -O0, in clang (ASan, UBSan, -O2) and gcc -O2; empty output (the program dies in `jump`) at
-O1, -O2 and -Os. At -O2 the code of `f` has no store of r4-r11 and no write to `jb` at all; with
`TCC_DISABLE_PASS=redundant_assign` the SETJMP sequence is there again. The IR line `0001: V0 <-- GlobalSym(..) SETJMP
Addr[StackLoc[-32]]` becomes `0001: NOP` in the dump after `redundant_assign` (first run, propagation group).
A second variable (`t` here) is needed: the function returns at line 260 when only VAR 0 exists.

## Root cause

source/opt/flat/memory/var_store_elim.c: `tcc_ir_opt_redundant_var_assign__timed`, lines 342-366 (the NOP at 352, the
pending record at 364-365). The only guards on the earlier instruction are the volatile ones (358-359) and the
address-taken test. Missing condition: the pending instruction must have no effect besides writing its destination
(`ir_op_pure_for_dead_var_dest(ir, q)` at line 43 of the same file, or at least not SETJMP/NL_SETJMP and the other
side-effecting ops that can carry a VAR dest).

## Likely fix

Before line 364 skip the record when `!ir_op_pure_for_dead_var_dest(ir, q)` (clear `pending_epoch[pos]`, `continue`), as
`dead_var_store_elim` does. The helper lists SETJMP, INIT_CHAIN_SLOT and ASM_OUTPUT as not pure; NL_SETJMP and
BUILTIN_APPLY fall in its `default: return 1` and should be added (neither was tried: the first writes a TEMP, the second
is not accepted by clang).

**Fix complexity:** S
