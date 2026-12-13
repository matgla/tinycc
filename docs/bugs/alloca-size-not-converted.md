# `__builtin_alloca` takes a floating size argument without converting it to size_t

**Status:** ready to verify · **Severity:** correctness (crash / miscompile) · **Found:** 2026-12-07 (review of `unary_builtin_alloca`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The argument is parsed with `"e"` (decay only), so the raw float/double bits reach `VLA_ALLOC` as the size.

## Reproducer

`out/a5.c`:

```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int fl(float d){ char *p=__builtin_alloca(d); memset(p,1,(int)d); return p[0]+p[(int)d-1]; }
int main(void){ printf("%d\n",fl(24.0f)); return 0; }
```

Judged `o0`: hosts print `2`; tcc -O0 and -O1 exit 250 with no output. The `double` variant `out/a2.c` is a `hit`: expected `6\n2\n`, -O1/-O2/-Os print only `6\n`.

## Root cause

`source/frontend/gen/builtin/fp.c:51` `unary_builtin_alloca`: `parse_builtin_params(0, "e")`; no pass involved.

Missing condition: the size operand must be converted to `size_t` before it is used.

## Regression lock

None.

## Likely fix

`parse_builtin_params(0, "l")` (VT_SIZE_T cast).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `unary_builtin_alloca` (`source/frontend/gen/builtin/fp.c`) parsed the
  size argument with `parse_builtin_params(0, "e")` (decay only), so a
  float/double argument reached `VLA_ALLOC` with its raw IEEE bits as the byte
  count — exit 250 with no output at every -O level for the float reproducer,
  truncated output for the double variant.
- Change: parse the size with `parse_builtin_params(0, "l")`, the VT_SIZE_T
  cast, so the argument is converted to `size_t` before it is used.
- Test: tests/ir_tests/1007_alloca_size_not_converted.c — the report's float
  reproducer unchanged, the double variant, and an integer-size control.
  `bench/basecheck.py`: base FAIL at -O0, -O1, -O2 and -Os (no output);
  fixed tree PASS at all four.
- Code size: finish.py totals -O1 7289802 (+0), -O2 6214502 (+0),
  -Os 6053738 (+0); no function grew. The 4 "new" functions at each level are
  the new test file itself entering the corpus.
- Not covered: nothing known.
