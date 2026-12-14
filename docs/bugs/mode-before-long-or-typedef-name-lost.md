# `__attribute__((mode(..)))` written before `long` or a typedef name is overwritten

**Status:** open · **Severity:** correctness (miscompile, layout / ABI) · **Found:** 2026-12-13 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`mode` rewrites the basic type at once, but a type specifier read later replaces it again. Block and file-scope
variables and typedefs are repaired by the second application in `decl`; struct members and parameters are not.
The open `mode-attribute-ignored-on-member-and-parameter.md` is about the attribute after the declarator and says the
before-the-type form works; it does so only when no later specifier sets the basic type (`int`, plain `unsigned`).

## Reproducer
`out/mode_other.c`:
```c
#include <stdio.h>
#include <stdint.h>
typedef unsigned u32;
struct S { __attribute__((mode(QI))) u32 a; __attribute__((mode(DI))) int32_t d; __attribute__((mode(QI))) long c; };
typedef __attribute__((mode(DI))) int32_t T1;
typedef __attribute__((mode(DI))) long T2;
static __attribute__((noinline)) void p(__attribute__((mode(QI))) u32 a, __attribute__((mode(DI))) long b)
{
  printf("%d %d %u %d\n", (int)sizeof a, (int)sizeof b, (unsigned)a, (int)(b >> 4));
}
static __attribute__((noinline)) void f(int v)
{
  struct S s = {v, v, v};
  printf("%d %d %d %d\n", (int)sizeof s.a, (int)sizeof s.d, (int)sizeof s.c, (int)sizeof s);
  printf("%d %d\n", (int)sizeof(T1), (int)sizeof(T2));
  p(v, v);
}
int main(void) { f(0x1234); return 0; }
```
| | output |
|---|---|
| gcc, clang | `1 8 1 24` / `8 8` / `1 8 52 291` |
| tcc -O0, -O1, -O2, -Os (judge verdict `o0`) | `4 4 4 12` / `8 8` / `4 4 4660 291` |

## Root cause
Pass: none (front end). source/frontend/gen/decl/btype.c, `parse_btype_body`: line 521 puts the mode into `t`; line
884 (`t &= ~(VT_BTYPE | VT_LONG)`, typedef name) and line 226 (`long`, `short`, `char`) replace it.
Missing condition: `ad->attr_mode` must be applied to the final basic type, after all specifiers.

## Regression lock
none

## Likely fix
Move lines 518-522 to `the_end`.

**Fix complexity:** S
