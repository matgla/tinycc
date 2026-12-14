# Brace elision into a struct that ends in an unnamed bit-field stops with "too many initializers"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When an array of structs is initialized with the inner braces left out, tcc moves to the next struct only when
the member list runs out (`f == NULL`). A trailing unnamed bit-field (`int : 4;`, `int : 0;`) is still a member in
that list, so the loop does not stop. The next value goes to `decl_designator`, which skips the unnamed bit-field,
finds no member left and reports "too many initializers". C 6.7.10 says unnamed bit-fields are not initialized
and take no initializer.

## Reproducer
```c
struct S { int a; int : 4; };
struct S x[2] = {1, 2};
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted (`x[0].a == 1`, `x[1].a == 2`) |
| tcc -O0, -O1 | `error: too many initializers` |

Same error with `int : 0;`, with `struct S x[] = {1, 2};` (file scope or local) and in the original program
(`alloc__decl_initializer/out/i.c`). Accepted: `{{1}, {2}}`, a single struct `struct S y = {1};`, an unnamed
bit-field before or between named members (`struct { int a; int : 4; int b; } x[] = {1, 2, 3, 4};`).

## Root cause
Pass: none (frontend initializer).
- source/frontend/gen/init/alloc.c:263-268 (`decl_initializer`, `do_init_list` loop): after one element,
  `f = f->next; if (no_oblock && f == NULL) break;`. With a trailing unnamed bit-field `f` is that field, not NULL,
  so the brace-elided struct does not end.
- source/frontend/gen/init/initializer.c:912-917 (`decl_designator`, `no_designator`): skips unnamed integer
  fields (`f->v & SYM_FIRST_ANOM`), reaches NULL and calls `tcc_error("too many initializers")`.
Missing case: the end-of-struct test in alloc.c does not skip unnamed bit-fields first. (gdb: the error is raised in
`decl_designator` called from the inner `decl_initializer`, as read.)

## Regression lock
none

## Likely fix
In the `do_init_list` loop, after `f = f->next`, skip unnamed bit-fields the way initializer.c:914 does
(`while (f && (f->v & SYM_FIRST_ANOM) && is_integer_btype(f->type.t & VT_BTYPE)) f = f->next;`) before testing
`no_oblock && f == NULL`.

**Fix complexity:** S
