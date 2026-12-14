# strlen of a frame buffer folds although a pointer to a higher element of the same array writes it (address above the range taken as another object)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `sb_range_undisturbed`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`sb_range_undisturbed` (and the call check it uses, `sb_call_preserves_range`) ignore every bare frame address at or
above `base_off + span`, on the assumption that it belongs to an object above the scanned range. With `char buf[16]`
and `strlen(buf + 2)` over the bytes `"ab\0"`, the address `buf + 8` is above the range but points into the same
array, so `p[-5]` through it writes `buf[3]`. The strlen inside the loop is still folded from the bytes stored before
the loop.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) void fill(char *p, int v) { p[-5] = (char)v; }
__attribute__((noinline)) int f(int n)
{
  char buf[16];
  int t = 0;
  buf[2] = 'a'; buf[3] = 'b'; buf[4] = 0;
  for (int i = 0; i < n; i++)
  {
    t += (int)strlen(buf + 2);
    fill(buf + 8, i == 0 ? 0 : 'c');
  }
  return t;
}
int main(void) { printf("%d\n", f(3)); return 0; }
```
(out/a1.c: through a call argument; out/a3.c: through a local `char *q = buf + 8; q[-5] = k;`, want `4`.)

| | a1.c | a3.c |
|---|---|---|
| clang (ASan+UBSan), clang -O2, gcc -O2 (-m32) | `5` | `4` |
| tcc -O0 | `5` | `4` |
| tcc -O1, -O2, -Os | `6` | `6` |
| tcc -O1, TCC_DISABLE_PASS=ssa_string_fold | `6` | `6` |
| tcc -O1, TCC_DISABLE_PASS=ssa:const_string_fold | `6` | `6` |
| tcc -O1, TCC_DISABLE_PASS=ssa_string_fold,ssa:const_string_fold | `5` | `4` |

Judge: `hit` for both (verifier, 2026-12-11). Both strlen folders reach the shared stack-strlen evaluator; switching
off both fixes the output.

## Root cause
Pass: ssa_string_fold and ssa:const_string_fold (the shared `ir_opt_eval_stack_strlen` in
source/opt/util/const_string_eval.c).
- `sb_call_preserves_range` (const_string_eval.c:527), line 544: `if (o >= base_off + span) continue;` skips the
  argument `buf + 8` of `fill` (a1.c).
- `sb_range_undisturbed` (const_string_eval.c:576), line 643: a bare frame address is refused only when
  `off < base_off + span`, so the `buf + 8` that becomes `q` (a3.c) is not seen as an escape (inferred from the
  code; the a3 output shows the fold, the IR path of the store through `q` was not dumped).

Missing condition: a frame address above the range may still point into the same object as the range; an address
escapes the range unless it is provably in a different stack object, not merely at a higher offset.

## Regression lock
none

## Likely fix
Give the check the extent of the stack object that holds the range (its frame slot) and treat any address inside
that object, above or below the range, like an address of the range; or refuse every bare frame address that is not
provably in a different object.

**Fix complexity:** M
