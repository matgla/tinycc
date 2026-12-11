# `&&label` of a label declared inside a statement expression hangs the compiler (cyclic label stack)

**Status:** open · **Severity:** compiler hang (rejects valid program) · **Found:** 2026-12-11 (Sonnet review of `label_pop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A label defined inside a statement expression `({ ... })` whose address is taken with `&&` makes tcc loop forever,
at every level (-O0 included). The same statement expression without `&&y` compiles. gcc and clang build and run it.

## Reproducer
out/e1.c (also out/a1.c, out/c1.c, out/d1.c, out/d2.c):
```c
#include <stdio.h>
__attribute__((noinline)) int g(int n){
  int r = ({ __label__ y; void *q=&&y; (void)q; y: n+1; });
  return r;
}
int main(void){ printf("%d\n",g(2)); return 0;}
```

| | output |
|---|---|
| gcc -m32 -O2, clang -m32 -O2 | `3` |
| tcc -O0, -O1 (armv8m-tcc -c) | no output: killed by `timeout 10` (judge: "Compilation timed out after 60 seconds", verdict `error`) |

out/d3.c (the same statement expression without `&&y`) compiles. A second statement expression in the same function
that takes `&&z` and jumps to it (`({ __label__ z; void *q=&&z; goto *q; z: n; })`) also hangs.

## Root cause
Pass: none (front end).
- source/frontend/gen/stmt/block.c:107: the statement expression's block pops its labels with
  `label_pop(&local_label_stack, o->llstk, is_expr)`, i.e. keep = 1.
- source/frontend/gen/sym/symtab.c:1690-1709 (`label_pop`): an address-taken label in IR mode is relinked onto
  `global_label_stack` (`s->prev = global_label_stack; global_label_stack = s;`) and the loop `continue`s.
- symtab.c:1786-1787: with keep set, `*ptop = slast` is skipped, so `local_label_stack` still points at `s`.

The enclosing block's pop (keep = 0) then starts from `s` again; `s` is LABEL_GONE but still address-taken, so it
takes the deferred path a second time and sets `s->prev = global_label_stack`, which is `s` itself: the chain
becomes a self-loop and `for (s = *ptop; s != slast; s = s1)` never ends. (This sequence is read from the source; the
hang itself and its dependence on `&&` are shown by the runs above.)
Missing condition: with keep set, a label moved to `global_label_stack` must not stay reachable from `*ptop` (or must
not be moved until the final pop).

## Regression lock
none

## Likely fix
In the deferred branch, do not relink when keep is set (leave the move to the outer pop, which sees the label once),
or skip a label that is already LABEL_GONE with an ELF symbol (`s->c > 0`) when it is met a second time.

**Fix complexity:** S
