# A VLA with an empty initializer `= {}` is refused

**Status:** open · **Severity:** correctness (valid C23 / GNU program refused) · **Found:** 2026-12-16 (review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
C23 (6.7.11) and GCC allow `int a[n] = {};`, which zeroes the array. tcc refuses every initializer of a VLA.

## Reproducer
`out/i.c`:
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f(int n)
{
  int a[n] = {};
  int s = 0;
  for (int i = 0; i < n; i++)
    s += a[i] + 1;
  return s;
}
int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```
Expected `5` (hosts accept it). tcc -O0: `error: variable length array cannot be initialized`, then `'a' undeclared`.

## Root cause
`source/frontend/gen/decl/decl.c:3098`, `decl`: `if (has_init && (type.t & VT_VLA)) tcc_error(...)`.
Missing condition: the error applies only to a non-empty initializer.

## Regression lock
None.

## Likely fix
Accept `{}` and clear the VLA's runtime size after allocating it.

**Fix complexity:** M
