# `__builtin_apply` ignores its size argument and forwards no stack arguments

**Status:** open · **Severity:** correctness (wrong code) · **Found:** 2026-12-07 (review of `unary_builtin_alloca`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

Only r0-r3 are restored; arguments that were passed on the stack are not copied for the forwarded call.

## Reproducer

`out/b2.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int s(int a,int b,int c,int d,int e,int f){ return a+b*10+c*100+d*1000+e*10000+f*100000; }
__attribute__((noinline)) int w(int a,int b,int c,int d,int e,int f){ 
#ifdef __clang__
 return s(a,b,c,d,e,f);
#else
 __builtin_return(__builtin_apply((void(*)())s, __builtin_apply_args(), 32));
#endif
}
int main(void){ printf("%d\n",w(1,2,3,4,5,6)); return 0; }
```

Judged `o0`: hosts print `654321` (gcc runs `__builtin_apply`, clang a direct call), tcc -O0 and -O1 print garbage (`-1635898415`, `-1597448415`).

## Root cause

`source/frontend/gen/builtin/fp.c:142` pops `size` unused; `BUILTIN_APPLY` has no operand for it.

Missing condition: `size` bytes of the incoming stack arguments must be on the outgoing stack at the call.

## Regression lock

None.

## Likely fix

Pass the size to the backend and copy that many bytes from `args[0]` to a newly reserved outgoing area (or reject calls that need it).

**Fix complexity:** M
