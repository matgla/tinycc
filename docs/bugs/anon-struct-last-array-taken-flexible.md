# -Warray-bounds is silent for an array that ends an anonymous struct but not the object's struct

**Status:** closed (fixed 2026-12-23: `find_field` reports when an enclosing anonymous member inside a struct has a successor via bit 2 of `via_anon_union`; `unary_member` leaves `member_flex` clear in that case) · **Severity:** diagnostics (missing warning) · **Found:** 2026-12-14 (Sonnet review of `unary_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`p->a[6]` on `int a[4]`, where `a` is the last member of an anonymous struct that more members follow, is not warned:
`a` is taken as a flexible trailing array.

## Reproducer
`out/anonflex.c`, `-Warray-bounds` (judge verdict `o0`):
```c
// diag: -Warray-bounds
#include <stdio.h>
struct M
{
  struct
  {
    int a[4];
  };
  int z[8];
};
struct M g;
__attribute__((noinline)) int f(struct M *p)
{
  return p->a[6]; // expect-warning: array subscript
}
int main(void)
{
  printf("%d\n", f(&g));
  return 0;
}
```

| | warning at line 14 |
|---|---|
| gcc -m32 -O2 -Warray-bounds | `array subscript 6 is above array bounds of 'int[4]'` |
| tcc -O0, -O1, -O2, -Os | none |

The same struct with `int a[4]` as a direct member (no anonymous struct) is warned by tcc at -O0 and -O2 (`array subscript 6 is above array bounds of 'int[4]'`).

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/unary.c:929 (`unary_member`): `!s->next` asks whether `s` is last in the member list it was
  found in. For a member `find_field` reached through an anonymous aggregate that list is the inner one.

Missing condition: a flexible-like array must also end every anonymous struct on the path to it, up to the object's
struct.

## Regression lock
none

## Likely fix
Have `find_field` report that an anonymous member on the path inside a struct (not a union) has a successor, and do not
set `member_flex` then.

**Fix complexity:** M
