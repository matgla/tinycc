# `__builtin_alloca` takes a floating size argument without converting it to size_t

**Status:** open · **Severity:** correctness (crash / miscompile) · **Found:** 2026-12-07 (review of `unary_builtin_alloca`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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
