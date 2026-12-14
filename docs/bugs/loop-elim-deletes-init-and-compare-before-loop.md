# ssa:loop_unroll deletes the IV's init and a compare before the loop that other code needs

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `try_eliminate_loop`) · **Reported by:** claude-sonnet-5-5

## Summary

`try_eliminate_loop` deletes the init of every IV, and every `CMP iv` + `JUMPIF` between that init and the loop, taking it for a
dead zero-trip guard. Wrong code at -O2 and -Os, plain C.

## Reproducers

Three programs, each with `#include <stdio.h>` and `#define NI __attribute__((noinline))`.

```c
/* a branch leaves between the init and the loop */
NI int f(int c){ int i=0, s=0; if(c) goto out; for(;i<100;i++) s+=3; out: return s*1000+i; }
int main(void){ printf("%d %d\n",f(0),f(1)); return 0; }
```

```c
/* the IV is read between the init and the loop */
NI int f(int k){ int i=0, s=0; int x=i+k; for(;i<100;i++) s+=3; return s+x; }
int main(void){ printf("%d\n",f(5)); return 0; }
```

```c
/* the compare is not a guard of the loop */
NI int f(int k){ int i=0, r=1; if(i<k) goto out; for(;i<100;i++){} r=2; out: return r; }
int main(void){ printf("%d %d\n",f(5),f(-5)); return 0; }
```

| program | clang, -O0, -O1 | -O2, -Os |
|---|---|---|
| 1 | `300100 0` | **`300100 300100`** |
| 2 | `305` | **`-2130706135`** |
| 3 | `1 2` | **`2 2`** |

clang with `-fsanitize=undefined,address` is silent. Right with `TCC_DISABLE_PASS=ssa:loop_unroll`; `TCC_IR_EXEC=200` names that
pass for all three.

Program 2 after the pass, the init of V0 gone: `0002: V2 <-- V0 ADD P0`.

## Root cause

`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop`: line 397 NOPs `init_idx` without a look at what lies between it and
the loop; lines 400-416 NOP a `CMP`/`JUMPIF` pair without testing its other operand, its condition or its target.

Missing conditions: **nothing between the init and the loop reads the IV or leaves**; **a deleted branch is never taken**.

## Regression lock

None.

## Likely fix

Keep the inits and the compares, and write the final values into the loop's region only. Dead code is removed by later passes.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: try_eliminate_loop in opt/flat/loop/loop_eliminate.c only needs to stop NOP-ing the init (397) and the CMP/JUMPIF pair (400-416) unless nothing between reads the IV and the branch is proven never taken; the simple form is to keep them.)
