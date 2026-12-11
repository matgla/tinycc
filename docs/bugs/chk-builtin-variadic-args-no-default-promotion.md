# `__builtin___s(n)printf_chk` passes float and bit-field variadic arguments without the default promotions

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `chk_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A direct `__builtin___sprintf_chk` / `__builtin___snprintf_chk` call does not apply the default argument promotions
to the arguments after the format: a `float` is passed as a 32-bit float (printf reads a double), bit-field values
are passed unextracted/unpromoted.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(float x, int y){ char b[64]; __builtin___sprintf_chk(b,0,__builtin_object_size(b,1),"%.2f %d",x,y); printf("%s\n",b); }
int main(void){ f(1.5f,7); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1.50 7` |
| tcc -O0 | `0.00 -2147482900` |
| tcc -O1, -O2, -Os | `0.00 808463920` |

`out/d_bf.c` (`struct { unsigned a:3; int b:5; unsigned c:9; }` = {5,-3,300} through `__builtin___snprintf_chk`,
`"%d %d %d"`): hosts `5 -3 300`; tcc -O0 and -O1 `77037 77037 77037`.

## Root cause
Pass: none (front end).
source/frontend/gen/builtin/chk.c:199 calls `chk_arg_conv(NULL, ...)` for every variadic argument of a direct
builtin; chk.c:85-90 then only runs `convert_parameter_type`. The callee is pushed unprototyped (chk.c:447), so no
promotion happens at the call either. Implicit (`-ffortify`) calls go through `gfunc_param_typed` and are not
affected.
Missing condition: an argument matched by `...` must get the default argument promotions (float to double, integer
promotion, bit-field load).

## Regression lock
none

## Likely fix
For arguments past the prefix of a direct builtin, run the ellipsis path of `gfunc_param_typed` (e.g. call it with
a `FUNC_ELLIPSIS` function type and a NULL parameter).

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_chk`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The variadic arguments of an explicit `__builtin___sprintf_chk` / `__builtin___snprintf_chk` call go through
`chk_arg_conv` with `ftype == NULL`, which only runs `convert_parameter_type` (type only, no value conversion). The
default argument promotions are never applied: a `float` is passed as a 32-bit float where `printf` reads a
double, and a bit-field member is passed without being extracted and sign/zero-extended. Plain `char` / `short`
locals happen to print right.

## Reproducer
```c
#include <stdio.h>
struct B { int a : 5; unsigned b : 3; };
__attribute__((noinline)) void f(float x, int y)
{
  char b[64];
  struct B s = {y, y};
  __builtin___sprintf_chk(b, 0, 64, "%.2f", x);
  puts(b);
  __builtin___sprintf_chk(b, 0, 64, "%d %d", s.a, s.b);
  puts(b);
}
int main(void) { f(1.5f, 31); return 0; }
```

| | output |
|---|---|
| gcc, clang | `1.50` / `-1 7` |
| tcc -O0 | `0.00` / `255 255` |
| tcc -O1, -O2, -Os | `-0.00` / `255 255` |

Run on QEMU (mps2-an505, `tcc_run`); the float line is garbage (a double read from where a 4-byte float was passed), so its text varies. The pack's `out/fl.c`, `out/va.c`, `out/nar.c` show the same (judge verdict
`o0`).

## Root cause
Pass: none (front end).
- source/frontend/gen/builtin/chk.c:85-90: `chk_arg_conv` with `ftype == NULL` does only `convert_parameter_type`.
- chk.c:199: every variadic argument of a builtin `_chk` call takes that path; only the implicit (fortified plain
  call) path reaches `gfunc_param_typed`, which does the promotions.
Missing condition: arguments past the format string must get the default argument promotions (float to double,
bit-field and narrow integers extracted and promoted to int).

## Regression lock
none

## Likely fix
In `chk_arg_conv`, for a builtin call, apply the same promotion `gfunc_param_typed` applies to an argument with no
parameter (the `...` case) to the variadic arguments.

**Fix complexity:** S
