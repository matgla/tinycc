# `@min`/`@max` of a narrow unsigned bit-field and a signed int is refused as a signed/unsigned mix

**Status:** open · **Severity:** rejects-valid · **Found:** 2026-12-10 (Sonnet review of `at_minmax`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`unsigned y : 3` promotes to `int` in C, so `@max(s.y, i)` has the usual arithmetic type `int` (as
docs/yasc_cheatsheet.md promises: "The result has the usual arithmetic type") and a negative `i` is harmless.
tcc forms the common type after the bit-field has already been extracted into a plain `unsigned int`, so it takes the
result as unsigned and refuses the program. A signed bit-field next to the unsigned one (`@max(s.w, s.y)`) is refused
the same way.

## Reproducer
`out/bug1b.c`:
```c
#include <stdio.h>
#ifdef __TINYC__
#define MX(a,b) @max(a,b)
#else
#define MX(a,b) ({ __typeof__((a)+(b)) _a = (a); __typeof__((a)+(b)) _b = (b); _a >= _b ? _a : _b; })
#endif
struct bf { unsigned y : 3; };
__attribute__((noinline)) int k1(struct bf s, int i) { return MX(s.y, i); }
__attribute__((noinline)) int k2(struct bf s, int i) { return MX(i, s.y); }
int main(void) {
  struct bf s = {5};
  printf("%d %d\n", k1(s, -3), k2(s, -3));
  return 0;
}
```

| build | result |
|---|---|
| gcc / clang (macro, `__typeof__((a)+(b))` = int) | `5 5` |
| tcc -O0 / -O1 / -O2 / -Os | `error: @max of signed 'int' and unsigned 'unsigned int': a negative value would compare as a huge one; cast one of them` |

Also `out/bug1.c` (`@max(s.w, s.y)`, signed `int w:4`; hosts `5`) and `out/c1.c` (`@min(s.y, i)`,
`@max(i, s.z)` with `unsigned z:20`, `@max(s.w, s.y)`; hosts `-2 100000 5`): judge verdict `error` for all three.

## Root cause
Pass: none (front end).
source/frontend/gen/builtin/misc.c: `at_operand` line 239 calls `gv()` on each operand before `at_minmax` forms the
common type. `gv()` extracts the bit-field and drops `VT_BITFIELD`, leaving `unsigned int`. `combine_types`
(source/frontend/gen/type/compare.c:728-731) promotes a narrow bit-field to `int` only when it still carries
`VT_BITFIELD` (`promote_bitfield_expr_type`, compare.c:630, whose comment notes it must run before `gv()`). So
misc.c:286 gets `unsigned int`, and the signed/unsigned check at 289-297 fires on the int operand.

Missing condition: the promoted type of a bit-field operand (int for a width below int's) is used to form the common
type, not the type left after extraction.

## Regression lock
none

## Likely fix
In `at_operand`, record the operand's promoted type (`promote_bitfield_expr_type` for a `VT_BITFIELD` operand) before
`gv()` and set `vtop->type` to it after the extraction (the extracted value is already zero/sign-extended), or call
`combine_types` on saved pre-`gv` types.

**Fix complexity:** S
