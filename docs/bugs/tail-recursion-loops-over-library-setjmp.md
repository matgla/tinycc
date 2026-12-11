# tail_recursion turns recursion into a loop in a function that calls library `setjmp`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tre_site_core`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
At -O2 and -Os the `tail_recursion` pass reuses one frame for all recursion levels even when the function calls the
library `setjmp`. A later `longjmp` must resume the older, still active invocation with its own parameters; after the
rewrite that invocation no longer exists, and the parameters held in its frame have the last trip's values.

## Reproducer
```c
#include <stdio.h>
#include <setjmp.h>
#define NI __attribute__((noinline))
static jmp_buf env;
NI void jump(int n){ if(n==0) longjmp(env,1); }
NI int f(int n,int k,int a,int b,int c,int d,int e,int g,int h,int i,int j,int l){
  if(n==k){ if(setjmp(env)) return n+a*2+b*3+c*5+d*7+e*11+g*13+h*17+i*19+j*23+l*29; }
  jump(n);
  if(n==0) return 5;
  return f(n-1,k,a+1,b+2,c+3,d+4,e+5,g+6,h+7,i+8,j+9,l+10);
}
int main(void){ printf("%d\n", f(6,3,1,2,3,4,5,6,7,8,9,10)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `3811` |
| tcc -O0, -O1 | `3811` |
| tcc -O2, -Os | `6115` |
| tcc -O2 with `TCC_DISABLE_PASS=tail_recursion` | `3811` |

Judge verdict `hit` (out/sj_plain.c). out/sj2.c adds an accumulator form (`return (a^l) + s(...)`): hosts `3811` `647`,
-O2/-Os `6115` `537`, and `3811` `647` at -O2 and -Os with `TCC_DISABLE_PASS=tail_recursion`.

## Root cause
Pass: tail_recursion.
- source/opt/flat/dce/infinite_self_recursion.c:486-530 (`tre_function_ok`) refuses `TCCIR_OP_SETJMP`, `NL_SETJMP`
  and the other listed ops (495-496), but a call to the library `setjmp` is an ordinary `FUNCCALLVAL` there and only
  sets `*memwrite` (504).
Missing condition: the function must call nothing that returns twice (`tcc_ir_calls_returns_twice`, which
sra.c:815, ptr_local_fwd.c:392 and entry_store_prop.c:1664 already test).

## Regression lock
none

## Likely fix
Return 0 from `tre_function_ok` (or `tcc_ir_opt_tail_recursion`) when `tcc_ir_calls_returns_twice(ir)`.

**Fix complexity:** S
