# dead_local_slot: with -fyasc-facts, an array handed to a `const T *view` parameter through a named view variable loses its stores

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (rework of the Sonnet review of `esp_ro_param`, entry_store_prop.c) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary

In yasc (the safe default, so -fyasc-facts is on at -O1+), a local array whose address is kept in a `const int *view`
variable and then passed to a `view` parameter has its element stores deleted by `dead_local_slot`: the callee reads
uninitialised stack. Passing `&a[0]` directly is right (out/ro0.yc, same). Wrong at -O1, -O2, -Os; -O0 right;
`-fno-yasc-facts` or `TCC_DISABLE_PASS=dead_local_slot` makes -O1 right.

## Reproducer

out/ro2.yc (judge: hit, irexec names dead_local_slot):

```c
// expect: 15
int printf(const char *fmt, ...);
__attribute__((noinline)) static int sum2(const int *view p)
{
  return p[0] + p[1];
}
__attribute__((noinline)) static int f(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  const int *view q = &a[0];
  return sum2(q);
}
int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```

| build | output |
|---|---|
| stated (`// expect:`) | `15` |
| tcc -O0 | `15` |
| tcc -O1, -O2, -Os | `268436735` |
| tcc -O1, TCC_DISABLE_PASS=dead_local_slot | `15` |
| tcc -O1 -fno-yasc-facts | `15` |

out/ro1.yc is a larger form (a store between two calls through the same view variable, both stores deleted). The
IR after dead_local_slot at -O1 (`-dump-ir-passes=dead_local_slot`, ro1's ro2 function) shows the stores of `a[1]`
turned into NOP while the call still gets the address through the VAR:

```
0002: T1 <-- P0 SHL #1
0003: NOP                       ; was StackLoc[-8] <-- T1
0004: V0 <-- Addr[StackLoc[-12]]
0005: PARAM0[call_0] V0
0006: CALL GlobalSym(1245) --> V1
0007: NOP                       ; was StackLoc[-8] <-- #4
0010: PARAM0[call_1] V0
```

## Root cause

Pass: dead_local_slot (`source/opt/flat/memory/dead_local_slot.c`, tcc_ir_opt_dead_local_slot_elim).

The use scan counts a VAR argument of a no-escape parameter as a tame use (lines 694-760: a VAR/PARAM operand read as
an lval is "just the value", and FUNCPARAMVAL with `dls_yf_noescape_call(...) >= 0` sets tame_here, line 760), so the
slot stays tame and its stores may be deleted when nothing reads them later. The block that records the read of such
an argument at its call (lines 937-965) starts with `if (a.is_lval) continue;` (line 945) and otherwise only accepts a
direct `Addr[StackLoc]`, a TEMP traced by dls_vreg_frame_off, or a vreg with a known vreg_slot. Inference (not shown by
a debug run): the VAR operand V0 arrives as an lval read and is skipped at line 945, so no read is recorded for
`a` at the call, and the stores before it look dead. Shown: disabling dead_local_slot or -fno-yasc-facts fixes it, and the
same function with `&a[0]` passed directly is right.

Missing condition: every argument form that the use scan accepts as a tame no-escape use (here a VAR holding the
address, read as an lval) must record a read of the object at the call; otherwise the use must make the slot non-tame.

## Regression lock

None.

## Likely fix

In the -fyasc-facts block, treat an lval VAR/PARAM argument as its value (look up vreg_slot of the VAR as the else
branch does) instead of skipping it, or keep line 760 from marking the use tame when the read cannot be recorded.

**Fix complexity:** S
