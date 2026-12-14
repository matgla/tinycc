# Leaving a nested VLA scope also frees an `alloca` block made in the enclosing VLA scope

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-07 (review of `unary_builtin_alloca`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

With a VLA live, `alloca`, then a nested scope with its own VLA: leaving the nested scope sets SP back to the value saved before the `alloca`, so later calls overwrite the block. GCC only frees what was allocated after the VLA being released.

## Reproducer

`out/a3.c`:

```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) void clob(int x){ volatile char b[200]; for(int i=0;i<200;i++) b[i]=(char)x; }
__attribute__((noinline)) int f(int n){
  int r=0;
  {
    char a[n]; a[0]=1;
    char *p=__builtin_alloca(64);
    memset(p,5,64);
    { char b[n]; b[0]=2; r+=b[0]; }
    clob(9);
    for(int i=0;i<64;i++) r+=p[i];
    r+=a[0];
  }
  return r;
}
int main(void){ printf("%d\n",f(16)); return 0; }
```

Judged `o0`: hosts print `323`, tcc -O0 and -O1 print `579`.

## Root cause

`source/frontend/gen/init/alloc.c:1125` (also 1202) takes the outer scope's `vla.loc` as the nested scope's restore point. `unary_builtin_alloca` (`fp.c:56-81`) moves SP but does not refresh that slot.

Missing condition: the SP restored on leaving a VLA scope must be at or below every `alloca` block made before that scope was entered.

## Regression lock

None.

## Likely fix

After `VLA_ALLOC` in `unary_builtin_alloca`, if an enclosing scope has `vla.num`, save SP again into the innermost such scope's `vla.loc` (not into `locorig`). Or have a nested scope always save its own SP at entry. Check `goto` and `continue` restores too.

**Fix complexity:** M
