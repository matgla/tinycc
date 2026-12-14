# A VLA bound's side effects run in operands C never evaluates (dead `?:` arm, `sizeof(sizeof(...))`, `_Alignof`, unchosen `__builtin_choose_expr` arm)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `post_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When `post_type` parses a non-constant array bound of a local (non-static) declarator, it clears `nocode_wanted`
unconditionally before `gexpr()`, so the bound is emitted even where the whole expression is not evaluated: the dead arm
of a constant `?:` or `&&`, the operand of an outer `sizeof` whose operand type is not variably modified, `_Alignof`,
and the unchosen arm of `__builtin_choose_expr`. A bound with side effects (`i++`) then runs. `_Generic`'s unselected
association is handled right (pack program b1.c).

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int i)
{
  int s = 0 ? (int)sizeof(int[i++]) : 1;
  s += (int)sizeof(sizeof(int[i++]));
  s += (int)_Alignof(int[i++]);
  s += __builtin_choose_expr(1, 1, sizeof(int[i++]));
  return i * 100 + (s > 0);
}
int main(void) { printf("%d\n", f(5)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan) | `501` |
| tcc -O0, -O1, -O2, -Os | `901` |

Each of the four forms adds one increment. Pack programs: a1.c (702 vs 502), b1.c f (602 vs 502), b3.c g
(`0 ? sizeof(int[n++]) + n : n`: 5 vs 4), d1.c (601 vs 501), d2.c (701 vs 501); judge verdict `o0` for all, -O1 output
identical to -O0 (QEMU, `tcc_run`).

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/declarator.c:618: `nocode_wanted = 0;` before `gexpr()` for every local VLA bound. The
  comment at 613-617 says this is so the size slot is initialized under `sizeof`/`typeof`, but it also discards the
  "this code is dead / unevaluated" state set by the enclosing `?:`, `&&`, `sizeof` of a non-VLA operand, `_Alignof`
  and `__builtin_choose_expr`. (Inference from the source; no patched build was run.)

Missing condition: the bound may be evaluated only if the enclosing expression is itself evaluated (C11 6.5.3.4p2: a
`sizeof` operand is evaluated only if its type is a VLA type; `_Alignof`'s operand never; dead arms never).

## Regression lock
none

## Likely fix
Distinguish "suppressed because it is the operand of a `sizeof`/`typeof` whose VLA size is needed" from "unevaluated
operand or dead code": clear only the former bit at 618 and keep the latter, or have `sizeof`/`_Alignof` tell
`post_type` whether the VLA's size will be evaluated.

**Fix complexity:** M

## Second way
(of docs/bugs/vla-bound-evaluated-in-unevaluated-operand.md: `post_type` clears `nocode_wanted` before it emits a
local VLA bound, so the bound runs under any outer `nocode_wanted`.)

`decl_init_template` (source/frontend/gen/init/alloc.c:542-544) parses the initializer of a local array over 256 bytes
once under `nocode_wanted++` as a constant probe. A `sizeof(int[n++])` element still emits its bound there (the
post_type path above). The probe then fails (the element is not a constant), the stream is rewound (603-604) and the
per-element pass emits the bound a second time, so `n++` runs twice.

```c
#include <stdio.h>
#define R4 1,2,3,4
#define R16 R4,R4,R4,R4
__attribute__((noinline)) void f(int n)
{
  int a[80] = {(int)sizeof(int[n++]) , R16, R16, R16, R16, 7};
  printf("%d %d\n", n, a[0]);
}
int main(void) { f(3); return 0; }
```
(`out/t5.c`; `out/t3.c` is the same with a sum)

| | output |
|---|---|
| gcc, clang (-m32) | `4 12` |
| tcc -O0, -O1, -O2, -Os | `5 16` |

A fix of the post_type report that keeps the outer `nocode_wanted` fixes this path too; a fix that only special-cases
`sizeof`/`?:`/`_Alignof` operands would leave it open.
