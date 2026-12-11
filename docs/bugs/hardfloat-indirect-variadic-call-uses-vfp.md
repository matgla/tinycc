# Hard float: a call through a pointer to a variadic function passes doubles in VFP registers

**Status:** open · **Severity:** correctness (miscompile, -mfloat-abi=hard only) · **Found:** 2026-12-08 (Sonnet review of `thumb_build_call_layout_from_ir`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A variadic callee takes every argument by the base (GPR/stack) standard. A call through a function pointer is
assumed non-variadic, so float/double arguments go to s/d registers and the callee reads garbage.

## Reproducer
`out/h.c`:

```c
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard")
#endif
#include <stdio.h>
#include <stdarg.h>
__attribute__((noinline)) int v(int n, ...)
{ va_list ap; va_start(ap, n); double d = va_arg(ap, double); double e = va_arg(ap, double); va_end(ap); return (int)(d * 4) + (int)(e * 100) + n; }
__attribute__((noinline)) int run(int (*p)(int, ...), double d, double e) { return p(1, e * 3, d * 5); }
int main(void) { printf("%d\n", run(v, 2.5, 7.25)); return 0; }
```

| build | output |
|---|---|
| hosts (judge) | `1338` |
| tcc -O0, -O1, -O2, -Os (-mfloat-abi=hard) | `1` |

Judge verdict `o0`. At -O1 `run` loads the two products into `d0`/`d1` (`vmov d0, sl, fp; vmov d1, r0, r1`) and
calls `blx r4`; `v` reads its variadic doubles from the GPR save area. `out/c.c` (one double) passes by luck, the value
still sits in r2:r3 from the soft-float multiply.

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-callsite.c: thumb_call_layout_abi_flags` sets `is_variadic` only from a
callee symbol (NULL for an indirect call); (arm-thumb-callsite.c:108); thumb_build_call_layout_from_ir lays the call out with that flag, called from
arm-thumb-call.c:3163 with a NULL sym for a non-symbol callee. The comment above the function states the assumption
("Indirect calls are assumed non-variadic"). The frame pre-pass (ir/codegen.c:4108) asks the same function. Missing condition: is_variadic comes from the type of the called
expression, for indirect calls too.

## Regression lock
none

## Likely fix
Record the call expression's function type (variadic or not) per call_id in the front end and have both users of
the flags (call emitter and the frame pre-pass in ir/codegen.c) read it.

**Fix complexity:** M
