# A parameter array bound with a side effect is dropped when its value folds to a constant

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `post_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a parameter array bound such as `int a[0 * i++ + 3]` or `int a[(i++, 3)]`, `post_type` evaluates the saved tokens
under `nocode_wanted`; the value folds to the constant 3, so the dimension is taken as a fixed array, not a VLA, and the
saved tokens are freed. The expression is not an integer constant expression, and the hosts evaluate it at function
entry (C11 6.9.1p10), so `i` is incremented there; tcc never does.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int i, int a[0 * i++ + 3])
{
  return i * 10 + a[0];
}
int main(void)
{
  int m[3] = {1};
  printf("%d\n", f(5, m));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan) | `61` |
| tcc -O0, -O1, -O2, -Os | `51` |

Pack program a3.c shows the same for an outermost (`a[(i++, 3)]`) and an inner (`a[][(i++, 3)]`) dimension: hosts
`61 61`, tcc -O0 and -O1 `51 51`. Judge verdict `o0`.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/declarator.c:554-557 and 577-581: the tokens are saved, then evaluated with `nocode_wanted = 1`.
- 622-627: a result that folded to `VT_CONST` is taken as the size (`an = 3`), `t1` stays without `VT_VLA`.
- 698 and 713 are then false and 725-726 free the tokens, so function entry never replays the side effect. (Read from
  the source; consistent with the outputs, no patched build.)

Missing condition: a parameter bound may be treated as constant (and its tokens dropped) only if it is an integer
constant expression, i.e. has no side effects.

## Regression lock
none

## Likely fix
Track whether the bound expression had side effects (or was a real constant expression) while it is folded; if not,
keep the tokens and replay them at entry even though the size is known.

**Fix complexity:** M
