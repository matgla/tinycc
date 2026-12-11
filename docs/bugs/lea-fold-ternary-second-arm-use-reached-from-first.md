# lea_fold folds the second arm's `T = &slot` into the join-point use, dropping the first arm

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of tcc_ir_opt_lea_fold) · **Reported by:** claude-sonnet-5-5

## Summary
`(c ? a : b)[2]` with two local arrays: at -O1/-O2/-Os the result always reads `a[2]`; `b` is never used.
The conditional expression leaves one temp T8 with two definitions, `T8 <-- Addr[a]` and `T8 <-- Addr[b]`, that meet at the join where T8 is used once.
lea_fold treats the second definition as the only one and rewrites the use to `StackLoc[b+8]`.

## Reproducer
Program: ~/.cache/tinycc-review/batch3/tcc_ir_opt_lea_fold/out/t2.c (also out/t1.c)
```c
__attribute__((noinline)) int g(int c, int x, int y){
  int a[4] = {x,x+1,x+2,x+3}, b[4]={y,y+1,y+2,y+3};
  return (c ? a : b)[2];
}
/* g(1,5,7) -> 7, g(0,5,7) -> 9 expected */
```
Hosts and tcc -O0: `7 9`. tcc -O1, -O2, -Os: `7 7`.
IR before (after compact_nops_pre_jthread):
```
0027: T8 <-- Addr[StackLoc[-40]]   0028: JMP to 30   0029: T8 <-- Addr[StackLoc[-20]]
0030: T9 <-- T8 ADD #8             0031: T10 <-- T9***DEREF*** [LOAD]
```
After fusion phase (compact_nops_pre_slfwd): `0027: T8 <-- Addr[StackLoc[-40]]  0028: JMP to 29  0029: T10 <-- StackLoc[-12] [LOAD]`.
With `-fno-lea-fold` the IR keeps `T8 <-- Addr[StackLoc[-20]]; T10 <-- T8 LOAD_INDEXED #8`.

## Root cause
source/opt/flat/fusion/lea_fold.c: tcc_ir_opt_lea_fold, the use search (lines 311-343) and use count (260-301) only look forward from the LEA and stop at a JUMP/JUMPIF instruction (`lf_jump_between`). The use here follows the LEA with no jump instruction in between, but it is also the target of the first arm's jump (a join label), and T8 has another definition on that path. Nothing checks that the use is not a branch target, or that lea_vr has a single definition in the function.

Missing condition: the LEA must be the only definition of the temp that reaches the use (no jump target between LEA and use, or lea_vr defined only once).

## Regression lock
none

## Likely fix
In the single-use scan, also reject if lea_vr has any other definition in the function (count dests over the whole function, not only after i), or if an instruction in (i, j] is a jump target. The first is the smaller change.

**Fix complexity:** S

## Found a second time, with another program

### a pass before sl_forward folds `T <-- Addr[slot]; ... T ADD #k` to a direct slot although the temp has a second definition on the other arm of a `?:`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of `tcc_ir_opt_sl_forward__timed`) · **Reported by:** claude-sonnet-5-5

### Summary
`(c ? x : y)[1]` reads `x[1]` for both values of `c`. Wrong code at -O1, -O2 and -Os. Not [stack-addr-cse-ignores-control-flow](stack-addr-cse-ignores-control-flow.md) (the two slots differ here).

### Reproducer
Program: `out/r_m4.c`
```c
#include <stdio.h>
__attribute__((noinline)) int m4(int c)
{
  int x[3], y[3];
  x[0] = 1; y[0] = 2; x[1] = 5; y[1] = 6;
  int r = (c ? x : y)[1];
  return r;
}
int main(void) { printf("%d %d\n", m4(0), m4(1)); return 0; }
```
-O0, clang, gcc: `6 5`. -O1, -O2, -Os: **`5 5`**. IR at `uninit_ub`: `T0 <-- Addr[StackLoc[-32]]` (idx 7), `T0 <-- Addr[StackLoc[-16]]` (idx 9), `T1 <-- T0 ADD #4`,
`V0 <-- T1***DEREF*** [LOAD]`. After the group of passes that ends with the dump `compact_nops_pre_slfwd`: `V0 <-- StackLoc[-12] [LOAD]` (only the second definition survives).
`TCC_DISABLE_PASS=sl_forward` does not help; the pass is in `source/opt/function_pipeline.c` lines 85-117, not isolated (no knob tried changed it).

### Root cause
Suspected `tcc_ir_opt_lea_fold` (`source/opt/flat/fusion/lea_fold.c` 200-300): it counts the uses of the LEA's temp by a linear scan from the LEA and stops at a
redefinition; the definition at idx 9 has one use and is folded, and the use is reached from the definition at idx 7 as well.
Missing condition: the use has no other reaching definition (the temp is defined once, or the use is dominated by the LEA).

### Likely fix
Fold only when the temp has one definition in the function, or when the use's block is dominated by the LEA.

**Fix complexity:** S

## Found a third time: a struct-valued ternary copies the wrong arm (and the pass is isolated)

**Found:** 2026-12-07, local review of `expr_cond_ternary` (qwen3.8-flash-next + qwen4-35b-a3b). The verifier first
rejected it because the report blamed the dump point `compact_nops_pre_slfwd`; that label follows a block of passes
gated by `-f` options, which `TCC_DISABLE_PASS` cannot switch off. Checked again by hand.

Program (`r3_4.c`):
```c
#include <stdio.h>

struct P {
    int x;
};

__attribute__((noinline)) int runtime_struct(int c, int xa, int xb)
{
    struct P a, b, r;
    a.x = 0;
    b.x = 0;
    r.x = 0;

    a.x = xa;
    b.x = xb;
    r = c ? a : b;
    r.x += 100;

    printf("rs a=%d b=%d r=%d\n", a.x, b.x, r.x);
    return a.x + b.x + r.x;
}

int main(void)
{
    printf("%d\n", runtime_struct(1, 1, 2));
    printf("%d\n", runtime_struct(0, 1, 2));
    return 0;
}
```
gcc, clang with ASan/UBSan, `tcc -O0`: `rs a=1 b=2 r=101`, `104`, `rs a=1 b=2 r=102`, `105`.
`tcc -O1`, `-O2`, `-Os`: the second call prints `rs a=1 b=2 r=101`, `104` (the `a` arm at `c == 0`).

The ternary leaves `T7 <-- Addr[StackLoc[-16]]` and `T7 <-- Addr[StackLoc[-8]]` on the two arms and
`T8 <-- T7***DEREF*** [LOAD]` at the join; after the block that ends at `compact_nops_pre_slfwd` the load is
`T8 <-- StackLoc[-8] [LOAD]`, the other arm's definition dropped. The same shape as above, with a direct deref instead
of `ADD #k`.

**The pass, isolated (QEMU mps2-an505, -O1):** `-fno-lea-fold` prints the correct output for this program and for
`r_m4.c` above (`6 5`); `-fno-indexed-memory`, `-fno-disp-fusion`, `-fno-bool-idempotent` and every
`TCC_DISABLE_PASS` name (each pass, and all gated passes together) leave it wrong. The root cause above,
`tcc_ir_opt_lea_fold`, is confirmed, not only suspected.
