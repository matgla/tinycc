# A member of an anonymous struct/union in a VLA struct gets the struct's size as its offset

**Status:** open · **Severity:** correctness (miscompile, every level; access past the object) · **Found:** 2026-12-14 (Sonnet review of `unary_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a struct with a VLA member, `s.y` where `y` belongs to an anonymous struct or union member is addressed at the
run-time size of the whole struct, if any direct member of the struct is a VLA (before or after the anonymous one).
Stores land past the object.

## Reproducer
`out/vanon.c` (judge verdict `o0`; clang rejects VLA members, gcc -m32 -O2 gives the expected line):
```c
// expect: 8123
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f(int n)
{
  struct { int a; struct { int x; int y; }; char v[n]; } s;
  memset(&s, 0, sizeof s);
  s.a = 1;
  s.x = 2;
  s.y = 3;
  unsigned char *b = (unsigned char *)&s.a;
  return (int)((unsigned char *)&s.y - b) * 1000 + s.a * 100 + s.x * 10 + s.y;
}
int main(void)
{
  printf("%d\n", f(16));
  return 0;
}
```

| program | gcc | tcc -O0 | tcc -O1 | tcc -O2 | tcc -Os |
|---|---|---|---|---|---|
| out/vanon.c (VLA after the anonymous struct) | 8123 | 28133 | 28133 | 28133 | 28133 |
| out/vanon_after.c (VLA before an anonymous union) | `77 4 8` | `77 4 16` | `77 4 16` | `77 4 16` | `77 4 16` |

The -O1/-O2/-Os columns were run with the verifier's `tcc_run` (out/vanon_lv.c, the first program with tcc -O0's output stated, is judged `same`).
The offset 28 is the size of the struct for n = 16 (4 + 8 + 16); in vanon_after.c the 16 is the size of the struct for n = 8 (8 + 4 + 4), so `s.x` is stored past the object.

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/unary.c:961 (`unary_member`): the preceding-VLA walk compares only direct members with `s`.
  `find_field` returns a member of an anonymous aggregate, which is never met, so any VLA anywhere in the struct sets
  `has_preceding_vla`.
- source/frontend/gen/type/size.c (`vpush_vla_struct_offset`): walks direct members only; with a target it does not
  find, it returns the size of the struct.

Missing condition: the run-time offset walk must find the target through anonymous members (and count only the VLAs
before the anonymous member that holds it).

## Regression lock
none

## Likely fix
Make `vpush_vla_struct_offset` descend: for an anonymous struct/union member that contains the target, stop at that
member's offset and add the target's offset within it. Base `has_preceding_vla` on the same walk.

**Fix complexity:** M
