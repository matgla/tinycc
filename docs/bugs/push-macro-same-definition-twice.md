# Two `#pragma push_macro` of the same definition save only one level

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `pragma_parse`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`push_macro` records a save by setting a flag on the macro's `Sym` (`s->type.ref = s`). A second push with no
`#define`/`#undef` in between marks the same `Sym` again, so only one level exists. The first `pop_macro` clears the
mark and the second finds nothing ("unbalanced #pragma pop_macro" warning) and leaves the current definition.

## Reproducer

```c
#include <stdio.h>
#define X 1
#pragma push_macro("X")
#pragma push_macro("X")
#pragma pop_macro("X")
#undef X
#define X 3
#pragma pop_macro("X")
int main(void)
{
  printf("%d\n", X);
  return 0;
}
```

| build | output |
|---|---|
| gcc, clang | `1` |
| tcc -O0 (judge verdict "o0") and every -O level (preprocessor) | `3`, plus the warning "unbalanced #pragma pop_macro" |
 Program: `out/dblpush.c`.
No pass is involved.

## Root cause

Pass: none (preprocessor).

`source/frontend/tccpp.c:pragma_parse`, lines 4867-4891: the push boundary is one flag per `Sym` (set at 4872), and pop (4876-4880)
finds it by `s->type.ref == s` and clears it.

Missing condition: every `push_macro` must add its own saved entry, also when the definition has not changed since the
previous push.

## Regression lock

None. `tests/tests2/77_push_pop_macro.c` redefines between its pushes.

## Likely fix

Keep a count of pushes on the `Sym` instead of a flag, or push a separate saved entry (name, `Sym`) on a per-state
stack for every `push_macro`. A count is not enough if pushes of different `Sym`s of one name can interleave out of
`define_stack` order, so the separate stack is the safer form.

**Fix complexity:** S
