# dead_vla_struct deletes a store through a temp that only one arm of a `?:` points into the dead VLA

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review of `analyze_dead_vla`) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
`*(c ? a + 1 : g) = 5` gives one TEMP two definitions. The `a + 1` arm taints it, so the STORE through it is deleted although the other arm writes a live object.

## Reproducer
Program: `out/t5.c`
```c
#include <stdio.h>
int g[4];
__attribute__((noinline)) void f(int n, int c) {
  int a[n];
  *(c ? a + 1 : g) = 5;
}
int main(void){ f(4,0); printf("%d\n", g[0]); f(4,1); printf("%d\n", g[0]); return 0; }
```
-O0, clang, gcc: `5`, `5`. -O1, -O2, -Os: `0`, `0`.

Program: `out/t6.c`
```c
#include <stdio.h>
int g[4], h[4];
__attribute__((noinline)) void f(int n, int c, int i) {
  int a[n];
  *(c ? g + i : a + i) = 5;
}
int main(void){ f(4,1,2); printf("%d\n", g[2]); f(4,0,1); printf("%d\n", g[1]); return 0; }
```
-O0, clang, gcc: `5`, `0`. -O1, -O2, -Os: `0`, `0`.

Program: `out/u4.c`
```c
#include <stdio.h>
__attribute__((noinline)) void f(int n, int c, int *p) {
  int a[n];
  *(c ? p : a + 1) = 5;
  a[0] = 1;
}
int main(void){ int z=0; f(4,1,&z); printf("%d\n", z); return 0; }
```
Pointer parameter as the other arm. -O0, clang, gcc: `5`. -O1, -O2, -Os: `0`.

Pass `dead_vla_struct`; with `TCC_DISABLE_PASS=dead_vla_struct` the difference is gone.

## Root cause
`source/opt/flat/dce/dead_vla.c`, `analyze_dead_vla`, lines 224-232 and 198-211: `tainted[]` is one flag per TEMP, set by any definition; other definitions are never looked at.
IR of t5: `T1 <-- StackLoc[-8] ADD #4` / `T2 <-- GlobalSym [LOAD]` / `T2 <-- T1 [ASSIGN]` / `T2***DEREF*** <-- #5 [STORE]`; the ADD, ASSIGN and STORE become NOP.

Missing condition: every definition of a tainted TEMP must produce an address inside the dead VLA.

## Regression lock
none

## Likely fix
Count TEMP definitions and return 0 when a TEMP about to be tainted has more than one.

**Fix complexity:** S
