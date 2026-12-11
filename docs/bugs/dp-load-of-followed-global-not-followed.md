# -Wreturn-local-addr: `g = &x; p = g; g = 0; return p;` is not reported (a read of a followed global gives no state)

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `dp_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A pointer read back from a global that holds a frame address is not followed: `g = &x; int *p = g; g = 0;
return p;` returns x's address with no warning at any level (clearing g also silences the global check).
gcc -O2 -Wreturn-local-addr reports "function returns address of local variable".

## Reproducer
`out/a6.c`:
```c
// diag: -Wdangling-pointer -Wreturn-local-addr
#include <stdio.h>
int *g; int *garr[4]; int gi;
__attribute__((noinline)) int *f(int c, int *h) {
  int x = 1;
  g = &x;
  int *p = g;
  g = 0;
  return p; // expect-warning: may return
}
int main(void){ int z=0; printf("%d\n", f(1,&z)!=0); return 0; }
```

| | line 9 |
|---|---|
| expected (gcc -O2: `function returns address of local variable`) | warning |
| tcc -O0, -O1, -O2, -Os | no output |

Judge verdict `o0`. Without `g = 0;` tcc reports only "stored in global 'g'" (line 6), never the return.

## Root cause
Pass: none (diagnostic, -Wreturn-local-addr).
- source/ir/lifetime.c:8436-8469 (`dp_value`): a SYMREF lvalue source (a load of a global) has no vreg and returns
  0, even when that global is a followed location whose bit is set in `c->f` (8574-8590 set it on the store).
  `p = g` (8611-8615) therefore gives p no state.
Missing condition: a load of a followed global that may hold a frame address yields a frame-address value.

## Regression lock
none

## Likely fix
In `dp_value`, for a SYMREF lvalue operand look up `dp_loc(c, op, 0)` and, when its bit is set, return a
DP_FRAME (or a DP_VIA naming the global) value; `dp_var_name` then needs a name for a location item.

**Fix complexity:** S
