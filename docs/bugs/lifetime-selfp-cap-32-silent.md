# -Wlifetime: past 32 checked `struct T * view` parameters, the 33rd and later get no member check, silently

**Status:** open · **Severity:** correctness (missing diagnostic: a leaked or dangling member goes unreported) · **Found:** 2026-12-11 (Sonnet review of `tcc_ir_lt_add_var`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A function with 33 `drop struct S *sN` parameters (or `const struct S *sN`) is checked for the first 32 only. Parameter
33 may leave `s32->b` unreleased (drop), or free `s32->a` through a read-only view, and nothing is said.

## Reproducer
`out/x33.c` (and `out/x32.c`, the control), generated: `// diag: -Wlifetime`, `#pragma yasc`, a prototype and a
definition of `rel` taking N `drop struct S *` parameters; the body frees both members of the first N-1 and only `a`
of the last; the closing brace carries `// expect-error: 's{N-1}->b' is not freed`.
```c
// diag: -Wlifetime
#pragma yasc
void free(drop void *?owned p);
struct S { char *?owned a; char *?owned b; };
void rel(drop struct S *s0, ..., drop struct S *s32);
void rel(drop struct S *s0, ..., drop struct S *s32)
{
  free(s0->a); free(s0->b);
  ...
  free(s31->a); free(s31->b);
  free(s32->a);
} // expect-error: 's32->b' is not freed
int main(void) { return 0; }
```

| | x32.c (32 params) | x33.c (33 params) |
|---|---|---|
| expected (comments) | `40: error: 's31->b' is not freed` | `41: error: 's32->b' is not freed` |
| tcc -O0 and every level | the same (judge `same`) | no diagnostic (judge `o0`) |

Also `out/d2.c` (40 `const struct S *` params, the last frees `s39->a`): no "is freed when 'bad' returns" error, which
`out/a2.c` (one such parameter) does get. (The pack's other programs, e*.c/d*.c/b*.c/c*.c, carry no expect comments
and a missing prototype, so their judge `o0` is from those, not from this bug.)

## Root cause
Pass: none (the IR lifetime check). source/ir/lifetime.c:197, `tcc_ir_lt_add_var`: `ir->lt_nb_selfp < 32` is part of
the condition that registers the parameter in lt_selfp (and its `drop` members in lt_dmembers). A parameter refused
there is not in lt_selfp; the exit check (lifetime.c:5293-5299, `for s < lt_nb_selfp`) never sees it, so nothing is
reported and nothing says the check stopped.
Missing condition: a parameter refused a lt_selfp slot must be said (one note) or the check must not be capped; never
dropped silently (same family as lifetime-owned-member-slots-cap-64.md and lifetime-global-temp-cap-silent.md).

## Regression lock
none

## Likely fix
Drop the cap: lt_grow already doubles lt_selfp (lifetime.c:201), so `< 32` only guards nothing; or warn once
"more than 32 view parameters: not checked".

**Fix complexity:** S
