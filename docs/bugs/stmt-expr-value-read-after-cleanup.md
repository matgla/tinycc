# The value of a statement expression is read after its block's cleanups ran

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-08 (Sonnet review of `try_call_scope_cleanup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The last expression of `({ ... })` stays an lvalue while the block's cleanups (attribute or `defer`) run. Same family
as `cleanup-attribute-runs-before-return-value-is-read.md`, but a different path: no `return` is involved.

## Reproducer
```c
#include <stdio.h>
static void clr(int *p) { *p = -1; }
__attribute__((noinline)) int f(int v) { int r = ({ int x __attribute__((cleanup(clr))) = v; x; }); return r; }
int main(void) { printf("%d\n", f(3)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `3` |
| tcc -O0, -O1, -O2, -Os | `-1` (judge `o0`, out/stmtexpr.c; levels run with `tcc_run`; -O1 `f` is `mvn.w r0, #0`) |

Also `o0`: out/se.c (scalar `({...}) + g`: tcc `99` at every level, hosts `103`; struct value: `-1`, hosts `9`) and out/defer.c (`#pragma yasc`,
`({ defer x = -1; x; })` gives `-1`, expected `3`).

## Root cause
Pass: none (front end). source/frontend/gen/stmt/block.c:87-94, `prev_scope(o, is_expr)`: calls `block_cleanup`
without first loading or copying the value on `vtop`. (Read from the source; not confirmed by a patched build.)
Missing condition: with cleanups pending, a statement expression's value is settled before they run.

## Regression lock
none

## Likely fix
When `is_expr` and `o->cl.s != o->prev->cl.s`, load the scalar or copy the struct to a temporary before
`block_cleanup`, as `defer_settle_return_value` does for returns (which itself skips attribute entries).

**Fix complexity:** S

## Second way

# A statement expression's value is read only after the other operand ran (no cleanup needed); the same lvalue also makes -Wtautological-compare say "self-comparison always true"

**Status:** open · **Severity:** correctness (miscompile, every level) + wrong diagnostic (false warning) · **Found:** 2026-12-09 (Sonnet review of op.c `fe_check_same_operands` group) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`({ g++; g; })` leaves its value on the value stack as the lvalue `g`, not as the value `g` had at the end of the
block. Whatever the other operand of the enclosing expression does to `g` before the value is used is seen: with a
call `h()` that stores to `g`, `({ g++; g; }) + h()` reads `g` after the call. This is the broken code of
`stmt-expr-value-read-after-cleanup.md` (the value of `({...})` stays an lvalue) reached without any cleanup or
`defer`; that report's likely fix (settle the value only when cleanups are pending) does not fix it.

The same lvalue is what Sonnet's program saw as a diagnostic bug: `fe_self_compare_simple` (op.c 350-364) finds two
identical lvalues `g` on both sides of `({ g++; g; }) == ({ g++; g; })` and `fe_check_self_compare` says "always
true" -- which is what tcc then computes. `fe_check_same_operands` and `uv_effects` are not involved: a stmt
expression counts as an effect (unary.c 377), and `({ g++; g; }) == g` (different tokens) warns the same way.

## Reproducer
`out/se_lval.c`:
```c
#include <stdio.h>
int g;
__attribute__((noinline)) int h(void) { g = 100; return 0; }
__attribute__((noinline)) int f(void) { return ({ g++; g; }) + h(); }
int main(void) { printf("%d\n", f()); return 0; }
```
Either evaluation order gives 1 (left first) or 101 (right first); 100 is neither.

| | output |
|---|---|
| gcc -O0/-O2, clang -O0/-O2 | `1` |
| tcc -O0, -O1, -O2, -Os (judge `o0`; levels with `tcc_run`) | **`100`** |

-O1 `f`: `ldr r0,[g]; adds r1,r0,#1; str r1,[g]; bl h; ldr r1,[g]; adds r0,r1,r0` -- `g` is loaded after `bl h`.

`out/se_lval2.c`: `({ g++; g; }) == ({ g--; g; })` prints `1` at -O0 and -O1, hosts `0` (judge `o0`; the result is 0
in either order). The diagnostic (out/p7.c, judge `o0`; also p6.c line 9):
```c
// diag: -Wtautological-compare
int g;
int a4(void) { return ({ g++; g; }) == ({ g++; g; }); }   /* tcc: self-comparison always evaluates to true; gcc: quiet */
```

## Root cause
Pass: none (front end). source/frontend/gen/expr/unary.c 366-377: after `block(STMT_EXPR)` the last statement's
SValue is left on vtop as is (VT_LVAL of `g`); nothing loads it before the parser goes on to the other operand.
(Shown by the disassembly; the exact place to load is an inference.)
Missing condition: the value of a statement expression is fixed at the end of the block, whatever runs afterwards.

## Regression lock
none

## Likely fix
At the end of a statement expression (unary.c after `block(STMT_EXPR)`, or in `prev_scope` for `is_expr`), turn an
lvalue scalar on vtop into an rvalue (`gv(RC_TYPE(...))` / copy a struct to a temporary) always, not only when
cleanups are pending; this fixes `stmt-expr-value-read-after-cleanup.md` too and makes `fe_self_compare_simple`
stop seeing a shared lvalue.

**Fix complexity:** S
