# `__builtin_apply` / `__builtin_return` keep only r0 of the result, so double and long long results are lost

**Status:** open · **Severity:** correctness (wrong code) · **Found:** 2026-12-07 (review of `unary_builtin_alloca`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`__builtin_apply` stores only a 32-bit result and `__builtin_return` reads it as `int`. A `double` function converts that int to double; a `long long` function loses r1.

## Reproducer

`out/b1.c`:

```c
#include <stdio.h>
__attribute__((noinline)) double d(double a){ return a*2.5; }
__attribute__((noinline)) double wd(double a){ 
#ifdef __clang__
 return d(a);
#else
 __builtin_return(__builtin_apply((void(*)())d, __builtin_apply_args(), 16));
#endif
}
__attribute__((noinline)) long long l(int a){ return a*0x100000001ll; }
__attribute__((noinline)) long long wl(int a){ 
#ifdef __clang__
 return l(a);
#else
 __builtin_return(__builtin_apply((void(*)())l, __builtin_apply_args(), 16));
#endif
}
int main(void){ printf("%f\n",wd(3.0)); printf("%lld\n",wl(5)); return 0; }
```

Judged `o0`: hosts print `7.500000\n21474836485\n`, tcc -O0 and -O1 print `0.000000\n21474836485\n` (the long long is right here only by luck). `out/b3.c` (a call between apply and return) is a `hit`: expected `21474836485`, -O1/-O2/-Os print `5`.

## Root cause

`source/frontend/gen/builtin/fp.c:148` (`ret_bt = VT_INT` on ARM) and `fp.c:198-201` (`__builtin_return` dereferences `int *`).

Missing condition: all result registers of the called function must be saved and returned according to the enclosing function's return type.

## Regression lock

None.

## Likely fix

Save r0 and r1 in the 8-byte block (64-bit dest) and have `__builtin_return` load by the current function's return type. Struct returns need a check as well.

**Fix complexity:** M
