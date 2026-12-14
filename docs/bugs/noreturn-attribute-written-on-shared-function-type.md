# A noreturn declaration through a typedef or typeof marks the shared function type: calls to other functions lose the code after them

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_dce__timed`, judged "o0") · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`noreturn` / `_Noreturn` on a function declared with a typedef'd or `__typeof__` function type is merged into the
shared type Sym (`type.ref->f`). Every other function of that type is then treated as never returning.

## Reproducer

`out/td.c` (judge: o0)

```c
#include <stdio.h>
#include <stdlib.h>
typedef void F(int);
int g;
F die;
F work;
__attribute__((noreturn)) F die;
void die(int x) { printf("die %d\n", x); exit(0); }
void work(int x) { g += x; }
__attribute__((noinline)) int run(int a) { work(a); printf("after %d\n", g); return g + 1; }
int main(void) { printf("%d\n", run(3)); die(g); }
```

| program | clang, gcc | tcc -O0 |
| --- | --- | --- |
| `out/td.c` | `after 3`, `4`, `die 3` | `3`, `die 3` |
| `out/to.c` (`extern __typeof__(work) die __attribute__((noreturn));`) | `after 3`, `4`, `die 3` | `3`, `die 3` |
| `out/nr.c` (`_Noreturn F die;`) | `after 6`, `7`, `die 6` | `3`, `die 6` |

`out/td.c` at the other levels (QEMU, `tcc_run`): -O1 prints nothing and times out (exit 124), -O2 prints nothing
and exits with 250: the code after `work(a)` is cut off as well, worse than at -O0.

Pass: none (front end; wrong at -O0 already).

## Root cause

`source/frontend/gen/decl/decl.c`, function-declaration branch of `decl`, line 3064:
`merge_funcattr(&type.ref->f, &ad.f);` writes into the Sym that the typedef or `__typeof__` operand also uses
(inferred from reading, not traced). The readers are `source/frontend/gen/builtin/call.c:3506` (`CODE_OFF()`) and
`source/opt/flat/dce/dce.c:28` (`tcc_ir_callee_is_noreturn`). Line 2709 (definitions) and 3047 (typedefs) call the same merge and were
not tested.

Missing condition: the type Sym that receives a declaration's `func_noreturn` must belong to that declaration alone.

Related: `noreturn-collapse-publishes-noreturn-on-shared-function-type.md` has the same shared Sym but another writer
(the optimizer, -O2 only); fixing that one does not fix this.

## Regression lock

none

## Likely fix

Copy `type.ref` before merging attributes that are not part of the type when the Sym came from a typedef or typeof,
or keep the declaration's noreturn on the function Sym.

**Fix complexity:** M
