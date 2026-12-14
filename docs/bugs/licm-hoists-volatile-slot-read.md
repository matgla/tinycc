# ssa:licm hoists the read of a `volatile` array element

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `licm_slot_addr_escapes`) · **Reported by:** claude-opus-5-5

## Summary

`volatile int a[2]` in a frame, `a[0]` read in a loop: the read runs once, before the loop. Wrong at -O1, -O2 and -Os. A `volatile int a`
is right.

## Reproducer

```c
#include <setjmp.h>
#include <stdio.h>
jmp_buf jb;
volatile int cnt = 2, once, sum;
__attribute__((noinline)) void f(int k)
{
  volatile int a[2];
  a[0] = k;
  do { setjmp(jb); sum += a[0] * 7; } while (--cnt > 0);
  if (!once) { once = 1; a[0] = 100; cnt = 1; longjmp(jb, 1); }
}
int main(void) { f(5); printf("%d\n", sum); return 0; }
```

`770` at -O0 and in clang, `105` at -O1, -O2 and -Os. Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with
`-fsanitize=undefined,address` is silent: `a` is volatile, so its value after the `longjmp` is the last one stored (C11 7.13.2.1).
Right with `TCC_DISABLE_PASS=ssa:licm`.

Without `setjmp`, `do { s += (a[0] * 7) ^ n; } while (--n > 0);` shows it in the code: the `ldr` is in front of the loop, with
arm-none-eabi-gcc -O2 it is inside.

## Root cause

```
0001: StackLoc[-12] <-- T0 [STORE]
0002: T1 <-- StackLoc[-12] MUL #7        hoisted
0004: CALL setjmp
```

`source/opt/flat/loop/licm.c`, `licm_is_direct_slot_read` (893) does not ask for `volatile`. `licm_is_direct_var_read` (768), the same
question for a variable, does (775).

Missing condition: **the access is not volatile**.

## Regression lock

None.

## Likely fix

`&& !irop_access_is_volatile(op)` in `licm_is_direct_slot_read`. Both callers (2783, 2807) then refuse the operand: 2788 sets
`has_deref`. Check that the bit is still on the operand when a pass folded a load into the ALU operation (`tcc_ir_access_is_volatile`).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: licm_is_direct_slot_read in licm.c lacks the volatile check that licm_is_direct_var_read already has.)
