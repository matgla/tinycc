# An `"r"` operand is given r7 while r7 is the frame pointer

**Status:** open · **Severity:** correctness (miscompile, wild store) · **Found:** 2026-12-16 (Sonnet review of `asm_gen_code`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary

In a function with a frame pointer (alloca here), an asm with enough register operands gets r7 for one of
them. The prologue pushes r7 and loads the operand into it. The output is stored as `[r7, #off]` before r7 is
restored, so it goes to an address based on the operand value.

## Reproducer

`out/fp7.c`. Judge verdict: `o0`.

```c
// expect: 28 5
#include <stdio.h>
__attribute__((noinline)) void use(int *p) { printf("%d ", p[1]); }
__attribute__((noinline)) int f(int n, int *v)
{
  volatile int *buf = __builtin_alloca(n * sizeof(int));
  int out[2] = {0, 0};
  buf[0] = 5;
  __asm__ volatile("add.w %0,%1,%2\n add.w %0,%0,%3\n add.w %0,%0,%4\n add.w %0,%0,%5\n add.w %0,%0,%6\n add.w %0,%0,%7"
                   : "=&r"(out[1]) : "r"(v[0]), "r"(v[1]), "r"(v[2]), "r"(v[3]), "r"(v[4]), "r"(v[5]), "r"(v[6]));
  use(out);
  printf("%d\n", buf[0]);
  return 0;
}
int main(void)
{
  int v[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  return f(4, v);
}
```

| level | output |
| --- | --- |
| expected | `28 5` |
| tcc -O0, -O1, -O2, -Os | `0 5` |

-O1 code: `stmdb sp!,{r5,r6,r7,r8} ; ... ; mov r7,ip ; ... ; str r0,[r7,#4] ; ldmia.w sp!,{r5,r6,r7,r8}`.

## Root cause

backend/arch/arm/thumb/arm-thumb-asm.c, `asm_compute_constraints` (lines 1076-1077 at the comment and the reservation of r11): "fp cannot be used yet"
reserves r11, but the frame pointer is `R_FP` = r7 (thumb.h:106). The `'r'` case picks from r0..r8.
`asm_gen_code` then stores outputs (line 794) before it restores r7 (line 839).

Missing condition: no asm operand may be allocated to the register that addresses the frame.

## Regression lock

None.

## Likely fix

Reserve `R_FP` in `asm_compute_constraints` when the function uses a frame pointer. A `"r7"` clobber in such a
function has the same exposure (not tried); GCC refuses it.

**Fix complexity:** S
