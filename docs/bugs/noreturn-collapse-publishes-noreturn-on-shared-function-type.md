# noreturn_collapse marks the function type Sym noreturn: every call through a type taken from that function loses its code after the call

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_noreturn_collapse`, judged "hit") · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

After collapsing a function that has a store, the pass sets `func_noreturn` in `sym->type.ref->f`, the function's
*type* Sym, not in a field of the function. A type Sym is shared by every expression that took its type from the
function: `__typeof__(&spin)`, `__typeof__(spin)`, and the result of `c ? spin : other` in plain C. A call through
such a type is lowered as a call that never returns (`call.c:1541` `s = vtop->type.ref`, `call.c:3506`
`if (s->f.func_noreturn) CODE_OFF()`), although the callee is another function that returns. The mechanism is inferred, not traced in a debugger: what the
frontend emits after the call under `CODE_OFF` is damaged: a string literal after the call is not emitted into `.rodata`, and the
relocation to it dangles.

## Reproducer

`t13b.c` (plain C, judge verdict: hit)

```c
#include <stdio.h>
int g;
void spin(void) { g = 1; for (;;) { g = g + 1; } }
__attribute__((noinline)) void other(void) { g = 5; }
__attribute__((noinline)) void run(int c)
{
  (c ? other : spin)();
  printf("after: %d\n", g);
}
int main(int argc, char **argv)
{
  run(argc < 5 ? 1 : 0);
  return 0;
}
```

`t9.c` is the same with `__typeof__(&spin) p = other; p();`. In `t4.c` (two different formats after the call) the
first `printf` prints with the format of the second one: `r=3 g=1` instead of `after other 3`.

| level | output |
| --- | --- |
| clang, gcc, tcc -O0, tcc -O1 | `after: 5` |
| tcc -O2, -Os | `INF` (the format string is not in `.rodata`; `printf` reads other data) |

Checks done: `armv8m-tcc -O2 -c` of t9.c has no `.rodata` section at all, with `-fno-dce` (it switches the pass off, and the other DCE passes with it)
`.rodata` holds `after: %d`. With `void spin(void) { for (;;) {} }` (no store, so nothing is published) the
program is correct (`t11.c`: same).

No known bug in docs/bugs/README.md covers this.

## Root cause

`source/opt/flat/dce/noreturn_collapse.c: tcc_ir_opt_noreturn_collapse`, lines 186-188:

```c
if (has_store && tcc_state && tcc_state->cur_func_sym && cur_func_sym->type.ref && !weak)
  tcc_state->cur_func_sym->type.ref->f.func_noreturn = 1;
```

Missing condition: the Sym that gets `func_noreturn` must belong to this function alone; `type.ref` may be shared
with other function types (typeof, conditional operator), so the flag must go to a per-function field or to a copy
of the type Sym. `infinite_self_recursion.c:130` publishes the same way.

## Regression lock

none

## Likely fix

Give the function its own type Sym before setting the flag (clone `type.ref` when it is reachable from other
declarations), or keep a flag on the function Sym and make the readers use it for direct calls (`dce.c:28`,
`call.c:2712/2850`, `arm-thumb-call.c:2364`, `tu_noreturn.c`, `tu_func_summary.c:661`, `func_purity.c:396`). The
indirect-call readers (`call.c:3506`) must not take the flag from the pointer type: a pointer type says nothing
about the callee.

**Fix complexity:** M
