# A same-scope typedef redefinition to a different struct of the same layout is accepted

**Status:** open · **Severity:** correctness (missing error; invalid program accepted) · **Found:** 2026-12-09 (Sonnet review of `compare_types_structural`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`typedef struct A T; typedef struct B T;` in one scope is an "incompatible redefinition" (C11 6.7p3), but tcc -O0 accepts it
when A and B have the same size and the same field offsets/types. The second typedef is silently dropped and `T` stays `struct A`.

## Reproducer
```c
// diag: -Wall
#include <stdio.h>
struct A { int a; };
struct B { int b; };
typedef struct A T;
typedef struct B T; // expect-error: redefinition
int main(void)
{
  T x;
  x.a = 1;
  printf("%d\n", x.a);
  return 0;
}
```
| compiler | line 6 |
|---|---|
| gcc 14 | `error: conflicting types for 'T'; have 'struct B'` |
| clang | `error: typedef redefinition with different types ('struct B' vs 'struct A')` |
| tcc -O0/-O1/-O2/-Os | no diagnostic; `T` stays `struct A` (front end, the same at every level) |

Judge verdict `o0` (p1.c, diag mode; host errors checked by the verifier). Also accepted without a diagnostic (verified
with armv8m-tcc -ccompat -c): `typedef struct { int a; } T; typedef struct { int b; } T;` (two anonymous structs,
different field names) and `typedef struct A V; typedef union U V;` with `struct A { int a; }; union U { int a; };`
(a struct and a union of the same layout).

## Root cause
Pass: none (front end). source/frontend/gen/type/compare.c:489 `compare_types_structural`, called from
source/frontend/gen/decl/decl.c:3034 as the fallback when a same-scope typedef redefinition fails `is_compatible_types`.
Its VT_STRUCT branch (l.515-531) compares the size (`s1->c`), field offsets (`f1->c`) and field types only: not the
tag, not the field names (`f1->v`), and not struct-vs-union: l.493-494 mask `type.t` with `TYPE_ID()`, which is
`VT_TYPE = ~(VT_STORAGE | VT_STRUCT_MASK)` (tcc.h:3533), and the union bit (`VT_UNION = 1 << VT_STRUCT_SHIFT | VT_STRUCT`,
tcc.h:3521) lies inside VT_STRUCT_MASK, so `t1 != t2` cannot tell them apart. Its comment (l.484-488) says it exists for auto-PCH replays that recreate the *same*
typedef with new Sym* instances, but it accepts any layout-equal pair.

## Regression lock
none

## Likely fix
Compare `IS_UNION` of both types, `f1->v != f2->v` per field (and `s1->v` tags when both are named) in the VT_STRUCT branch; or restrict the fallback in decl.c
to the PCH replay case (a flag set while replaying).

Missing condition: the structural comparison must require the same struct/union kind, equal tags and equal field names, not only equal layout.

**Fix complexity:** S
