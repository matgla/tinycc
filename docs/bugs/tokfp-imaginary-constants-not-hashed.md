# The operand token hash ignores the value of imaginary constants: `sizeof(q[... 2i])` is "the same expression" as `q[... 1i]`

**Status:** open · **Severity:** wrong diagnostic (false warning, front end, -Wsizeof-pointer-memaccess) · **Found:** 2026-12-10 (Sonnet review of `tokfp_add`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tokfp_add` (source/frontend/tccpp.c:53) mixes the value of a constant token into the running token hash only for
the integer kinds (`tok <= TOK_CULONG`, `TOK_CBITINT..TOK_CUBITINT`), `TOK_CFLOAT`, `TOK_CDOUBLE`/`TOK_CLDOUBLE` and
`TOK_STR`/`TOK_LSTR`. `TOK_HAS_VALUE` also covers the imaginary constants `TOK_CFLOAT_I`, `TOK_CDOUBLE_I`,
`TOK_CLDOUBLE_I`, `TOK_CINT_I` (0xcd-0xd0); for them only `tok + 1` is hashed. Two spans that differ only in the value
of an imaginary constant get the same hash, and `fe_span_same` (source/frontend/gen/expr/infix.c:390) calls them the
same expression. The -Wsizeof-pointer-memaccess check (source/frontend/gen/builtin/call.c:758) then warns that the
sizeof argument "is the same expression as the destination". tcc itself does not warn for `memset(q[1], 0,
sizeof(q[2]))`, so this is a false positive by tcc's own rule. (-Wtautological-compare is shielded: a
comparison of two `n + (int)__imag__ 1i`-like operands does not warn in tcc at all, see the pack's
self-comparison-missed-after-real-imag-extension.md.)

## Reproducer
`out/imag6.c` (`// diag: -Wsizeof-pointer-memaccess`):
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) void r(char *q[4], _Complex double z)
{
  memset(q[(int)__imag__(z + 1.0)], 0, sizeof(q[(int)__imag__(z + 2.0)]));   /* line 6 */
}
__attribute__((noinline)) void g(char *q[4], _Complex double z)
{
  memset(q[(int)__imag__(z + 1i)], 0, sizeof(q[(int)__imag__(z + 2i)]));     /* line 10 */
}
int main(void)
{
  char a[8] = {1}, b[8] = {1};
  char *q[4] = {a, b, a, b};
  _Complex double z = 0.0 + 0.0i;
  r(q, z);
  g(q, z);
  printf("%d\n", a[0] + b[0]);
  return 0;
}
```

| | diagnostics |
|---|---|
| expected (no expect line); clang | none |
| gcc | lines 6 and 10: its own, type-based check ("the same pointer type 'char *' as the destination"), not a "same expression" claim |
| tcc -O0 (judge verdict `o0`), every level (front end) | line 10: "argument to 'sizeof' in 'memset' call is the same expression as the destination" |

`out/imag5.c` (judge `o0`) shows the same with `1.0i`/`2.0i` (line 10), next to its correct warning on line 6.

## Root cause
Pass: none (front end, preprocessor token hash).
source/frontend/tccpp.c:58-74 (`tokfp_add`): the value branches test `tok <= TOK_CULONG || TOK_CBITINT..TOK_CUBITINT`,
`TOK_CFLOAT`, `TOK_CDOUBLE || TOK_CLDOUBLE`, `TOK_STR || TOK_LSTR`; `TOK_CFLOAT_I`, `TOK_CDOUBLE_I`, `TOK_CLDOUBLE_I`
and `TOK_CINT_I` fall through with only `tok + 1` in `v`.
Missing condition: every token kind for which `TOK_HAS_VALUE` holds and that reaches the parser, imaginary constants
included, must mix its value into the hash.

## Regression lock
none

## Likely fix
Extend the float branch to `TOK_CFLOAT_I`, the double branch to `TOK_CDOUBLE_I`/`TOK_CLDOUBLE_I` and the integer
branch to `TOK_CINT_I` (its value is in `tokc.i`).

**Fix complexity:** S
