# `__auto_type` / `auto` initializer with a label inside a statement expression: "duplicate label"

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-10 (Sonnet review of `decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`decl_auto_infer` parses the initializer of an `auto` / `__auto_type` declaration twice: once unevaluated to take its
type, then again for real from the saved tokens. A label defined inside a statement expression of the initializer is
pushed on the function's label stack (as LABEL_DEFINED) by the first parse; the replay meets the same label again and
`block` refuses it as a duplicate.

## Reproducer
`out/a3.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int k)
{
  __auto_type x = ({ int r = k; goto l; r = 99; l: r + 1; });
  return x;
}
int main(void)
{
  printf("%d\n", f(4));
  return 0;
}
```

| | output |
|---|---|
| gcc -O2, clang (ASan, UBSan), clang -O2 | `5` |
| tcc -O0, -O1 | `a3.c:4: error: duplicate label 'l'` |

Judge verdict `error` (the hosts take the program).

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/decl.c:2146-2158 (`decl_auto_infer`): the type-only parse (`expr_eq()` at 2149 under
  `nocode_wanted++` / `unevaluated_operand++`) runs the statement expression's `block`, which defines `l`;
  nothing undoes it before the replay set up at 2190-2194.
- source/frontend/gen/stmt/block.c:1521-1525: the replay finds `l` already LABEL_DEFINED and errors.

Missing condition: the type-only parse of an `auto` initializer must leave no label (or other function-level state)
behind.

## Regression lock
none

## Likely fix
Save `global_label_stack` before the first parse and pop the labels it added (`label_pop` back to the saved top) before
the replay; or take the type with a parse that does not define labels.

**Fix complexity:** S
