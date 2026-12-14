# gfunc_regpair_note_asm_names scans each asm string literal alone: a function name split across adjacent literals is missed and valid asm is rejected at -O1+

**Status:** open · **Severity:** correctness (valid program rejected at -O1+) · **Found:** 2026-12-09 (Sonnet review of `gfunc_regpair_note_asm_names`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Adjacent string literals in an asm statement are one string to C (and to gcc/clang). `gfunc_regpair_note_asm_names`
records the identifiers of the asm strings of a saved (deferred) body so that functions those names spell out stay
AAPCS, but it scans every `TOK_STR` token of the body on its own. An identifier cut by a literal boundary
(`"bal fo" "o"`) is never recorded, so `foo` is still made an r0/r1 (register-pair aggregate return) function, and when
the asm is later assembled `gfunc_regpair_asm_sym` stops with "asm cannot define it or change its binding".

## Reproducer
```c
#include <stdio.h>
typedef struct { int a, b; } P;
static P __attribute__((noinline)) foo(int x) { P p = {x + 1, x * 3}; return p; }
int __attribute__((noinline)) user(int x)
{
  P a = foo(x);
  __asm__ volatile(".glo" "bal fo" "o");
  return a.a + a.b;
}
int main(void)
{
  printf("%d\n", user(5));
  return 0;
}
```

| build | result |
|---|---|
| hosts | `21` |
| tcc -O0 | `21` |
| tcc -O1 / -O2 / -Os | compile error: `p4.c:9: error: 'foo' returns its aggregate in r0/r1 to its direct calls: asm cannot define it or change its binding` |

The same program with `".global foo"` written as one literal compiles at -O1 (the name is recorded and `foo` stays
AAPCS).

## Root cause
Pass: none (front end, deferred-body bookkeeping for the r0/r1 aggregate return).
source/frontend/gen/sym/elfsym.c:399-429 (`gfunc_regpair_note_asm_names`, called from decl.c:1084): the identifier
scan runs over `cv.str` of each `TOK_STR` separately; consecutive `TOK_STR` tokens of one asm statement are not joined,
so an identifier that continues into the next literal is recorded as two fragments (`fo`, `o`). `gfunc_regpair_asm_named`
then answers 0 for `foo`, arm-thumb-emit.c:1702 lets it become r0/r1, and the error comes from elfsym.c:331.
Missing condition: the names noted must be the identifiers of the concatenated asm string, so a name cut at a literal
boundary is still recorded.

## Regression lock
none

## Likely fix
Concatenate each run of adjacent `TOK_STR` tokens inside the asm parentheses before scanning (or carry the trailing
identifier characters of one literal into the scan of the next).

**Fix complexity:** S
