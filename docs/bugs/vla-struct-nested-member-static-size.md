# A struct holding a VLA struct as a member is laid out as if the VLA were empty

**Status:** open · **Severity:** correctness (miscompile: members overlap) · **Found:** 2026-12-14 (Sonnet review of `unary_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`struct { struct S in; int w; } o;` where `struct S` has a VLA member gives `w` the offset it would have with an empty
VLA. Writing `o.in.v[i]` overwrites `o.w`. GCC accepts this GNU extension and places `w` after the VLA.

## Reproducer
`out/vnest2.c` (judge verdict `o0`; clang rejects VLA members, gcc -m32 -O2 gives the expected line):
```c
// expect: 1234 42
#include <stdio.h>
__attribute__((noinline)) void f(int n)
{
  struct S { int a; char v[n]; };
  struct { struct S in; int w; } o;
  o.w = 1234;
  o.in.a = 42;
  for (int i = 0; i < n; i++)
    o.in.v[i] = 0;
  printf("%d %d\n", o.w, o.in.a);
}
int main(void)
{
  f(8);
  return 0;
}
```

| | gcc | tcc -O0 | tcc -O1 | tcc -O2 | tcc -Os |
|---|---|---|---|---|---|
| out/vnest2.c | `1234 42` | `0 42` | `0 42` | `0 42` | `0 42` |

-O1/-O2/-Os run with the verifier's `tcc_run`; out/vnest2_lv.c (tcc -O0's output stated) is judged `same`.

## Root cause
Pass: none (front end).
- source/frontend/gen/store/struct_copy.c:33 (`struct_has_vla_member`): only direct members with `VT_VLA` count, so
  the outer struct is treated as fixed size (`unary_member`, unary.c:934 and :957, adds the static offset).
  That the layout code also takes the inner struct's static size is an inference from the output.

Missing condition: a member whose struct type has a VLA member (at any depth) makes the containing struct variably
sized.

## Regression lock
none

## Likely fix
Either make `struct_has_vla_member` recursive and have the layout and `vpush_vla_struct_offset` use the run-time size
of such members, or reject the nesting with an error.

**Fix complexity:** M
