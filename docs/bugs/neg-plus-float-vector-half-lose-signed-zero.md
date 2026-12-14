# Unary `-` / `+` on a float vector or `_Float16` is computed as `0 - x` / `0 + x`: signed zero is lost

**Status:** open · **Severity:** correctness (wrong code at -O0; the cause is in the front end) · **Found:** 2026-12-08 (Sonnet review of `unary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`-x` must flip the sign and `+x` must leave the value. For a floating vector and for `_Float16`, `-(+0.0)` gives `+0.0` and `+(-0.0)` gives `+0.0`.

## Reproducer
`out/a.c` (float and double vectors):

```c
#include <stdio.h>
typedef float v4f __attribute__((vector_size(16)));
typedef double v2d __attribute__((vector_size(16)));
__attribute__((noinline)) void neg(v4f *r, v4f a) { *r = -a; }
__attribute__((noinline)) void pos(v4f *r, v4f a) { *r = +a; }
__attribute__((noinline)) void negd(v2d *r, v2d a) { *r = -a; }
int main(void) {
  v4f a = {0.0f, -0.0f, 1.0f, -2.0f}, r;
  v2d d = {0.0, -0.0}, rd;
  int i;
  neg(&r, a);
  for (i = 0; i < 4; i++) printf("%d %f\n", __builtin_signbit(r[i]) != 0, (double)r[i]);
  pos(&r, a);
  for (i = 0; i < 4; i++) printf("%d %f\n", __builtin_signbit(r[i]) != 0, (double)r[i]);
  negd(&rd, d);
  for (i = 0; i < 2; i++) printf("%d %f\n", __builtin_signbit(rd[i]) != 0, rd[i]);
  return 0;
}
```

`out/h.c` (`_Float16`):

```c
#include <stdio.h>
__attribute__((noinline)) void f(_Float16 a, _Float16 b) {
  _Float16 n = -a, p = +b;
  printf("%d %d\n", __builtin_signbit((float)n) != 0, __builtin_signbit((float)p) != 0);
}
int main(void) { f(0.0f, -0.0f); f(2.0f, 1.0f); return 0; }
```

| output (sign bit, value) | hosts | tcc -O0 |
|---|---|---|
| `a.c` `-a` | `1 -0` `0 0` `1 -1` `0 2` | `0 0` `0 0` `1 -1` `0 2` |
| `a.c` `+a` | `0 0` `1 -0` `0 1` `1 -2` | `0 0` `0 0` `0 1` `1 -2` |
| `a.c` `-d` | `1 -0` `0 0` | `0 0` `0 0` |
| `h.c` | `1 1` / `1 0` | `0 0` / `1 0` |

Judge verdict `o0` for both. `tcc_run` on QEMU: a.c at -O1 and -O2, h.c at -O1 and -Os print the same wrong lines as -O0 (front end: every level).

## Root cause
Pass: none (front end). `source/frontend/gen/expr/unary.c`, `unary`, lines 1388-1401 (`-`) and 1427-1431 (`+`): the test is `is_float(vtop->type.t)`, which is false for a vector (its element type is not looked at) and for `VT_HALF` (`is_float`, `core/predicates.c:28`, does not list it). Both take the integer path: `vpushi_of(t, 0); gen_op('-' / '+')`.

Missing condition: the integer desugaring `0 - x` / `0 + x` may be used only when neither the operand nor its vector element is a floating type.

## Regression lock
none

## Likely fix
Treat `VT_HALF` and vectors with a floating element as floating: negate by flipping the sign bit (per element for vectors), and make `+` a plain value conversion with no addition.

**Fix complexity:** M
