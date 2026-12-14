# `__auto_type` of a VLA name is rejected; `__auto_type r = &vla` reads garbage through `*r`

**Status:** open · **Severity:** correctness (miscompile at every level) + rejects valid program · **Found:** 2026-12-10 (Sonnet review of `decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`decl_auto_infer` takes the new variable's type from the initializer's type and decays arrays only when the type has
`VT_ARRAY`. A VLA type is `VT_VLA | VT_PTR` without `VT_ARRAY` (declarator.c:686), so it is not decayed:
1. `__auto_type p = v;` (v a VLA): `p` gets the VLA type itself, and the declaration then fails with "variable length
   array cannot be initialized"; `p` is undeclared afterwards.
2. `__auto_type r = &v;` (pointer to VLA): accepted, but `(*r)[i]` and `sizeof *r` give garbage.

## Reproducer
Case 1, `out/d1.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  int v[n];
  for (int i = 0; i < n; i++)
    v[i] = i * i;
  __auto_type p = v;
  return p[n - 1] + (int)sizeof(p) * 0;
}
int main(void) { printf("%d\n", f(5)); return 0; }
```
Case 2, `out/d4.c`: the same with `__auto_type r = &v; return (*r)[n - 1];`.

| | d1.c | d4.c | d2.c (`(*q)[n-1] + sizeof *q / sizeof(int)`) |
|---|---|---|---|
| gcc -O2, clang (ASan, UBSan) | `16` | `16` | `21` |
| tcc -O0 | `error: variable length array cannot be initialized` / `'p' undeclared` | `268457072` | `268457077` |
| tcc -O1 | same error | `-2147483632` | `-2147483627` |
| tcc -O2, -Os | same error | `-2147483632` | not run |

Judge verdicts: d1.c `error`, d2.c and d4.c `o0`. Writing the type out (`int (*q)[n] = &v;`, `out/d3.c`) is right
(`same`).

## Root cause
Pass: none (front end).
- Case 1: source/frontend/gen/decl/decl.c:2160 (`decl_auto_infer`) tests `it.t & VT_ARRAY`, which a VLA type
  (`VT_VLA | VT_PTR`, source/frontend/gen/decl/declarator.c:686) does not have; 2171 does not clear `VT_VLA` either,
  so `decl` sees a VLA with an initializer and errors at decl.c:3098-3099.
- Case 2 (inference, not shown by a dump): the type of `&v` is a pointer whose target is v's VLA type, tied to the
  runtime size slot of v's declaration; the new variable takes it as is and the dereference does not get a valid VLA
  object/size, unlike the written `int (*q)[n]`, whose declarator builds its own VLA type and size slot.

Missing condition: a type taken from an initializer must be decayed when it is a VLA, and must not carry a VLA type
the new variable does not own.

## Regression lock
none

## Likely fix
In `decl_auto_infer`, decay `VT_VLA` as `VT_ARRAY` (element type, then `mk_pointer`); for a pointer to a VLA, rebuild
the target as a VLA type with its own size slot copied from the source's (as a VLA typedef does), or reject it with a
diagnostic.

**Fix complexity:** M
