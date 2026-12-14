# The bound of a pointer-to-VLA parameter (`int (*q)[n]`) is never evaluated: `sizeof *q` reads an uninitialized slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `post_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a parameter `int (*q)[n]` the `[n]` suffix is parsed with `TYPE_PARAM` and without `TYPE_NEST`, so `post_type`
files it as the parameter's outermost dimension in `tcc_state->vla_param_exprs`, keyed by the array's Sym. Function
entry (`func_vla_arg`) looks that list up by the parameter's own `type.ref` (the pointer's target Sym), never finds
it, and `func_vla_arg_code` sees `vla_array_str == NULL`. The size slot is never stored; `sizeof *q`, indexing
`q[i][j]` and any side effect in the bound are wrong or lost.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int g(int n, int (*q)[n])
{
  return (int)sizeof *q;
}
int main(void) { static int m[64]; printf("%d\n", g(3, (void *)m)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan) | `12` |
| tcc -O0, -O1, -O2, -Os | `-2130706440` (stack garbage) |

-O0 code of `g`: `sub sp,#8; ldr r0,[sp,#4]; add sp,#8; bx lr` -- `n` is never read, the slot is never written.
Pack programs: e2.c `(*q)[n++]` (host 4012, tcc -2130703440: `n` not incremented either), e3.c (13 vs 1), d3.c g
(4014 vs 268459162 at -O0, 3070 at -O1). Judge verdict `o0` for all.

## Root cause
Pass: none (front end / function entry).
- source/frontend/gen/decl/declarator.c:698 / 713: `(*q)[n]` reaches 713 (`TYPE_PARAM`, no `TYPE_NEST`) and is filed in
  `vla_param_exprs` with `param = s` (the array Sym) instead of `s->vla_array_str`.
- source/backend/generators/function.c:2148-2160 (`func_vla_arg`): matches `vla_param_exprs[i].param == arg->type.ref`,
  the pointer's own Sym, so it never matches; `func_vla_arg_code` (2075-2084) finds `vla_array_str` NULL.
  (Mechanism read from the source; the missing store is shown by the disassembly above.)

Missing condition: a dimension is the parameter's outermost one (converted to a pointer) only if the parameter's final
type is that array, not a pointer to it.

## Regression lock
none

## Likely fix
When a pointer is applied around the array (the nested `(*q)` declarator), store the bound in `s->vla_array_str` as for
an inner dimension, so `func_vla_arg_code` evaluates it; keep `vla_param_exprs` for the real outermost dimension.

**Fix complexity:** M
