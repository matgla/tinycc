# The value of a statement expression that ends in an array keeps its array type (sizeof gives the array size)

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-11 (Sonnet review of `unary_paren`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The value of `({ char q[10]; q; })` is an rvalue: the array decays to a pointer (gcc and clang: `sizeof` gives the
pointer size, 4 on the target). tcc leaves the result with the array type, so `sizeof(({ ...; q; }))` is 10 and
`typeof(({ ...; q; }))` is an array type. Using the value at run time (`char *p = ({ ... z; })`) works; what is wrong
is the type of the expression.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x){
  char *p = ({ static char z[10]; z; });
  return (int)sizeof(({ char q[10]; q; })) + (int)sizeof(({ static char z[10]; z; })) + x + (p!=0);
}
int main(void){ printf("%d\n", f(1)); return 0; }
```

| | output |
|---|---|
| gcc, clang (-m32) | `10` |
| tcc -O0, -O1, -O2 | `22` |

Program `out/b1.c` (judge verdict `o0`; -O1 and -O2 run with `tcc_run` by claude-opus-5-5 print 22 too). Also
`out/b2.c` (`sizeof(({ int a[5]; a; })) + 1`: hosts 5, tcc 21), `out/c2.c` h1 (`sizeof ({ a; }) == sizeof(int*)` is 0
under tcc) and h6 (`sizeof(typeof(({ char c[7]; c; })))` is 7 under tcc, 4 on the hosts), `out/a3.c` f6.

## Root cause
Pass: none (front end).
source/frontend/gen/expr/unary.c: unary_paren, the `tok == '{'` branch (lines 366-378): after `block(STMT_EXPR)` the
value left on vtop keeps the array type of the last expression statement; nothing converts it to a pointer (by reading;
the fix could also sit where block() leaves the statement expression's value).

Missing condition: the result of a statement expression is an rvalue, so an array (or function) result must decay to
a pointer.

## Regression lock
none

## Likely fix
After `block(STMT_EXPR)` / `skip(')')`, if vtop has an array or function type, apply the array-to-pointer
(function-to-pointer) conversion the front end uses for an rvalue operand, so the type becomes pointer to element.

**Fix complexity:** S
