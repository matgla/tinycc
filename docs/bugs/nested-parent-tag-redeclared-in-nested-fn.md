# A nested function cannot redeclare a `struct`/`union`/`enum` tag of the enclosing function at the same block depth

**Status:** open · **Severity:** rejects-valid (compile error on a valid GNU C program) · **Found:** 2026-12-16 (review of `nested_env_enter`) · **Reported by:** Antigravity, 2026-12-16

## Summary
A GNU nested function that declares a `struct`, `union`, or `enum` tag with the same name as a tag from the enclosing function at the same `local_scope` depth (e.g., both at the top-level body `local_scope == 1`) is rejected with `error: struct/union/enum already defined`. GCC accepts it because the nested function's tag shadows the parent's tag in the inner function's scope.

## Reproducer
`out/nest_tag_redecl.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int parent(void) {
  struct S { int x; };
  enum E { EA = 10 };
  int child(void) {
    struct S { int y; };
    enum E { EB = 20 };
    struct S s = { 7 };
    return s.y + EB;
  }
  return child() + EA;
}
int main(void) {
  printf("%d\n", parent());
  return 0;
}
```

| build | output |
|---|---|
| `gcc` (host) | `37` |
| `armv8m-tcc -c -ccompat` (`-O0`, `-O1`, `-O2`, `-Os`) | `nest_tag_redecl.c:6: error: struct/union/enum already defined` / `7: error: struct/union/enum already defined` / `9: error: field not found: y` |

## Root cause
Pass: none (front end).
`source/frontend/gen/nested/nested.c:570-581` (`nested_env_enter`): parent tag Syms (`nf->parent_struct_tag_syms[j]`) are linked into `tag_heads` via `sym_set_tag_head(tv, tag)` without saving `tag->sym_scope` and setting it below the nested function's scopes (e.g. `-1` or `0`), leaving the parent's `sym_scope` (typically `1`). When the nested function declares `struct S` or `enum E` at `local_scope == 1`, `struct_decl` (`source/frontend/gen/decl/struct.c:1269`) sees `s->sym_scope == local_scope` and treats it as a redefinition of the parent's tag instead of pushing a shadowing tag.
Missing condition: a parent tag Sym bound for the nested body must sit at a `sym_scope` below every scope of the nested body.

## Regression lock
none

## Likely fix
In `nested_env_enter` (`nested.c:570-581`), save `tag->sym_scope` alongside `e->tag_prev[j]` (in `NestedEnv`) and set `tag->sym_scope = -1` (or `0`, below the nested body's scopes) while linked; restore `tag->sym_scope` in `nested_env_unlink` (`nested.c:591-597`).

**Fix complexity:** S
