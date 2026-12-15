# `__attribute__((cleanup(1)))` crashes the compiler: `sym_find`/`external_global_sym` on a non-identifier token

**Status:** open · **Severity:** crash (invalid code: compiler SIGSEGV instead of reporting an error, every level) · **Found:** 2026-12-14 (review of `parse_attribute`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When `__attribute__((cleanup(ARG)))` is given a non-identifier argument such as `1`, `parse_attribute` calls `sym_find(tok)` and `external_global_sym(tok, &func_old_type)` without checking `tok >= TOK_IDENT`. The compiler warns about an implicit declaration of `'1'` and then dereferences invalid symbol state, crashing with `SIGSEGV` (`rc=139`).

## Reproducer
`/tmp/tinycc-review/attr_cl1.c`:
```c
void f(void) {
    int x __attribute__((cleanup(1))) = 0;
}
```
- `gcc -c`: `error: cleanup argument not an identifier` (`rc=1`).
- `clang -c`: `error: 'cleanup' argument is not a function` (`rc=1`).
- `armv8m-tcc -ccompat -O0 -c` and `-O2 -c`:
  ```
  warning: implicit declaration of function '1'
  Segmentation fault (core dumped)
  ```
  (`rc=139`).

## Root cause
Pass: none (front end attribute parser). `source/frontend/gen/decl/attribute.c`, `parse_attribute`, lines 655-675 (`case TOK_CLEANUP1` / `case TOK_CLEANUP2`):
`skip('(');` is immediately followed by `s = sym_find(tok);` and (when `NULL`) `external_global_sym(tok, &func_old_type);` without checking `if (tok < TOK_IDENT)`.

Missing condition: `tok` must be an identifier before calling `sym_find` / `external_global_sym`.

## Regression lock
none.

## Likely fix
In `attribute.c:660` (`TOK_CLEANUP1`/`2`), check `if (tok < TOK_IDENT) expect("identifier");` right after `skip('(');`.

**Fix complexity:** S
