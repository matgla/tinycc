# `yasc_export_capture` mistakes exported compound literal initializers and `enum : __typeof__(...)` for function bodies

**Status:** open · **Severity:** correctness (rejects valid code at every level) · **Found:** 2026-12-16 (review of `yasc_export_capture`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`yasc_export_capture` assumes any `'{'` at nesting level 0 immediately after `')'` (when `!tag_waits`) opens a function body, and rejects it in a non-inline `export` declaration. Exported variables initialized with a compound literal (`= (int){ 42 }`, `= (const int[]){ 10, 20 }`) and exported enums whose underlying type uses `__typeof__(...)` (`enum E : __typeof__(1) { ... }`) are rejected as invalid function bodies in the export section.

## Reproducer

`out/t06_export_compound_lit.c` (also `out/t19_export_enum_typeof.c`):
```c
#pragma yasc
#include <stdio.h>

module m_cl export {
  int cl_val = (int){ 42 };
  const int *cl_ptr = (const int[]){ 10, 20 };
}

export public {
  int main(void);
}

int main(void)
{
  printf("%d %d\n", cl_val, cl_ptr[1]);
  return 0;
}
// expect: 42 20
```
- Without `export`, `enum E : __typeof__(1) { EA = 1, EB = 2 };` (`out/t19b_enum_typeof_noexport.c`) compiles and prints `2`.
- Inside `export { ... }`, `tcc -O0` (judge verdict `error`):
  - `t06_export_compound_lit.c`: `an exported function's body in the export section: declare it there and define it below the section...`
  - `t19_export_enum_typeof.c`: fails on the same check (`'e' undeclared` / incomplete type)

## Root cause

Pass: none (front end). `source/frontend/gen/decl/module.c:yasc_export_capture` (lines 3862-3880):

```c
      else if (t == '{')
      {
        if (!tag_waits && prev == ')')
        {
          end = YASC_END_HEAD;
          break;
        }
        tag_waits = 0;
      }
      else if (t == '(')
      {
        if (prev != TOK_ATTRIBUTE1 && prev != TOK_ATTRIBUTE2 && prev != TOK_borrows && prev != TOK_takes &&
            prev != TOK_owned && prev != TOK_UNION && prev != '@')
          tag_waits = 0;
      }
```

1. Once `'='` has been seen at `level == 0`, the declaration is an object initializer, not a function header; `(type){...}` has `prev == ')'` right before `'{'`.
2. In `enum E : __typeof__(1) { ... }`, `'('` after `TOK_TYPEOF1`/`TOK_TYPEOF2`/`TOK_TYPEOF3` (or `TOK_ALIGNOF*`) clears `tag_waits = 0`, so `')'` before `'{'` triggers `YASC_END_HEAD`.

Missing condition: `yasc_export_capture` must not enter `YASC_END_HEAD` after `'='` at `level == 0`, nor clear `tag_waits` on `'('` of `__typeof__`/`typeof`/`_Alignof` in an enum/struct header.

## Regression lock

None.

## Likely fix

Track `seen_eq` at `level == 0` and suppress `YASC_END_HEAD` when `seen_eq` is set; also keep `tag_waits` across `TOK_TYPEOF1..3` (and `TOK_ALIGNOF*` / `TOK_SIZEOF`) `'('` arguments.

**Fix complexity:** S
