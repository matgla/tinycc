# A call to an inline function loses a side effect written inside a statement expression

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
At -O1, -O2 and -Os the caller gets the constant result of `f(5)` and the assignment to `g` inside `({ ... })` never happens.

## Reproducer
`out/stmtexpr.c`
```c
#include <stdio.h>
int g;
static inline int f(int x) { return ({ g += x; 7; }); }
__attribute__((noinline)) void run(void) { int r = f(5); printf("%d\n", r); printf("%d\n", g); }
int main(void) { run(); return 0; }
```
judge: `hit stmtexpr.c {"want": "7\n5\n", "got": {"O1": "7\n0\n", "O2": "7\n0\n", "Os": "7\n0\n"}}`

Other judge hits, each with its own program in `out/`: `stmtasn.c` (plain `=`), `stmtcall.c` (a call), `forstmt.c` (a `for` loop), `asmstmt.c` (an asm output), `complit.c` (inside a compound literal).

## Root cause
No pass is identified: in the verifier's pass-disabling runs the output stayed wrong. In the -O1 dump the first IR listed for `run` is already `V0 <-- #7` with no write to `g`.
Inferred, not demonstrated: front-end constant evaluation of the call, whose side-effect scan does not look inside nested braces. Consistent with this, `out/ctl_top.c` (a compound assignment outside any braces of the expression) is judged same.
Missing condition: a call is folded only if no brace that the evaluation parses holds a side effect.

## Likely fix
Make the constant evaluation give up on a `{` inside an expression.

**Fix complexity:** S
