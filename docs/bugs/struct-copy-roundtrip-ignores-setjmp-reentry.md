# struct_copy_roundtrip_elim removes `B = A; setjmp; A = B`: the return from longjmp runs the second copy alone

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_struct_copy_roundtrip_elim`) · **Reported by:** claude-sonnet-5-5

## Summary
`__builtin_setjmp` is the IR op `TCCIR_OP_SETJMP`: it returns twice, and the second return (after a `longjmp`) enters the code that
follows the op without passing the copy before it.  The scan between C1 and C2 (lines 312-338) treats `SETJMP` as a benign op and
the instruction after it carries no `is_jump_target`.  With `B = A` before the setjmp and `A = B` after it, the second return runs
`A = B` with the snapshot of the first pass, which resets A.  The pass removes both copies, so A keeps what was written between the
two returns.  Wrong code at -O1, -O2 and -Os.  Not in README.md (`const-agg-fold-ignores-longjmp-edge.md` is another pass).

## Reproducer
Program: `~/.cache/tinycc-review/son55/struct_copy_roundtrip_elim__tcc_ir_opt_struct_copy_roundtrip_elim/out/p9.c`
```c
#include <stdio.h>
#include <string.h>
struct S { int x[24]; };
static volatile int cnt;
static volatile int acc;
__attribute__((noinline)) void jump(void **jb) { __builtin_longjmp(jb, 1); }
__attribute__((noinline)) int f(int v)
{
  struct S b, a;
  void *jb[5];
  for (int i = 0; i < 24; i++) a.x[i] = v + i;
  memcpy(&b, &a, sizeof a);
  int r = __builtin_setjmp(jb);
  memcpy(&a, &b, sizeof a);
  acc += a.x[2] * 10 + r;
  a.x[2] += 100;
  if (cnt < 2) { cnt++; jump(jb); }
  return acc;
}
int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```
`a` is rewritten in full by the second copy before it is read after each longjmp, so no value is indeterminate.  Three passes read
`a.x[2] == 7`: 70 + 71 + 71.

| level | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `212` |
| tcc -O1, -O2, -Os | `3212` (70 + 1071 + 2071) |

`./judge out/p9.c` says `hit`.  With `-fno-redundant-store-elim` the two `memcpy` calls stay.  (The `if (setjmp(..) == 0)` form is
not affected: the JUMPIF between the copies stops the scan.  The result of the setjmp is used after C2 here so that no branch sits
between.)

## Root cause
`source/opt/flat/memory/struct_copy_roundtrip_elim.c`, `tcc_ir_opt_struct_copy_roundtrip_elim`, loop 312-338, IR:
```
CALL memcpy               C1
T7 <-- Addr[StackLoc[-224]] SETJMP Addr[StackLoc[-256]]
...
CALL memcpy               C2
```
`SETJMP` is not a store, call, jump or jump target.  Missing condition: no `SETJMP` / `NL_SETJMP` between C1 and C2, because the
op is a second entry into the straight line.

## Likely fix
In the scan loop set `ok = 0` for `TCCIR_OP_SETJMP` and `TCCIR_OP_NL_SETJMP` (the same line can take `INLINE_ASM`, see
struct-copy-roundtrip-ignores-inline-asm-write.md).

**Fix complexity:** S
