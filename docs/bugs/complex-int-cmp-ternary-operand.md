# `(s ? x : y) == z` on `_Complex int` uses the selected value as the address of its imaginary part

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `gen_complex_int_cmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Integer `==`/`!=` variant of complex-select-value-used-as-address.md (which is about `gen_complex_float_mul`): the
`?:` result is a non-lvalue `_Complex int` value, and `gen_complex_int_cmp` takes it for memory. The imaginary part
is read from the address `value + 4`, so equal values compare unequal.

## Reproducer
`out/a1.c` (t3; t1/t2, calls returning `_Complex int`, are right):
```c
#include <stdio.h>
__attribute__((noinline)) _Complex int mk(int a,int b){ _Complex int z; __real__ z=a; __imag__ z=b; return z; }
__attribute__((noinline)) int t3(int s,_Complex int x,_Complex int y,int a,int b){ return (s?x:y)==mk(a,b); }
int main(void){
 _Complex int x; __real__ x=5; __imag__ x=6;
 printf("%d\n",t3(1,x,x,5,6)); printf("%d\n",t3(0,x,x,5,9));
 return 0;}
```

| | output |
|---|---|
| gcc, clang (-m32) | `1` / `0` |
| tcc -O0, -O1, -O2 | `0` / `0` |

(full a1.c: hosts `1 0 0 1 1 0`, tcc -O0/-O1/-O2 `1 0 0 1 0 0`; judge verdict `o0`, -O1/-O2 run with tcc_run.)

IR before optimizations of `int t3(int s,_Complex int x,_Complex int y,_Complex int z){ return (s?x:y)==z; }` at -O0:
```
0008: T1 <-- StackLoc[-16] [LOAD]
0010: T1 <-- StackLoc[-8] [LOAD]
0011: CMP T1,P4
0013: T4 <-- T1 ADD #4
0016: CMP T4***DEREF***,T6***DEREF***
```

## Root cause
Pass: none (front end). source/frontend/gen/op/complex.c: gen_complex_int_cmp, lines 85-89 (`vdup` of the operand)
and 121-127 (`incr_offset(l_elem)`; 133-140 for the right operand): the operand is assumed to be an lvalue in memory.
Missing condition: a non-lvalue, non-constant complex operand must be stored to a held temp slot before it is split.

## Regression lock
none

## Likely fix
Spill a non-lvalue complex operand to a held temp at the start of gen_complex_int_cmp, or make `?:` on complex types
yield a local lvalue (which would fix the float report as well).

**Fix complexity:** S
