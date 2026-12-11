# cast<ptr(T *)> of an _Alignas array member is rejected unless -Wcast-align is on

**Status:** open · **Severity:** correctness (valid program rejected; the error depends on a warning flag) · **Found:** 2026-12-10 (Sonnet review of `yc_known_align`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yc_known_align` (source/frontend/gen/type/yasc_cast.c:203) raises the operand's known alignment by what its place
guarantees, `cast_source_place_align` (source/frontend/gen/type/assign_check.c:610). For an array member that answer
comes from the `array_member_last` note, and the note is only taken when `-Wcast-align` is wanted
(source/frontend/gen/expr/unary.c:1099). Without the flag the note is missing, the known alignment is the element's
(1), and `cast<ptr(uint64_t *)>(gs.buf)` is an error although `buf` is `_Alignas(8)` at offset 8 of a global. With
`-Wcast-align` the same program builds and runs.

## Reproducer
```c
#pragma yasc
#include <stdint.h>
#include <stdio.h>
struct S { char tag; _Alignas(8) char buf[16]; };
static struct S gs;
static __attribute__((noinline)) int t3(void)
{
  gs.buf[0] = 7;
  uint64_t *p = cast<ptr(uint64_t *)>(gs.buf);
  return (int)(*p & 0xff);
}
int main(void)
{
  printf("%d\n", t3());
  return 0;
}
// expect: 7
```

| build | result |
|---|---|
| stated output | `7` |
| tcc -O0 (and every level), default flags | `error: cast<>: the alignment rises from 1 to 8: add align, or declare the object _Alignas(8)` (judge: `error`) |
| tcc, `// flags: -Wcast-align` | builds, prints `7` (judge: `same`) |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/unary.c:1099:
`if (s && (s->type.t & VT_ARRAY) && !(s->type.t & VT_VLA) && tcc_warn_wanted(warn_cast_align)) array_member_note(...)`.
The note feeds `cast_source_place_align` (assign_check.c:617), which yasc's cast<> uses through `yc_known_align`
(yasc_cast.c:211) to decide whether `align` is needed. The flag dependence is shown directly by the two builds above.

Missing condition: the array member note must be taken whenever a yasc cast<> may read it (`tcc_state->yasc`), not
only when `-Wcast-align` is wanted.

## Regression lock
none

## Likely fix
Take the note under `tcc_warn_wanted(warn_cast_align) || tcc_state->yasc` (unary.c:1099). The comment above
`array_member_note` ("for -Wcast-align") should name cast<> too.

**Fix complexity:** S
