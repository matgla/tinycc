# `ms_feed` misclassifies yasc pointer qualifiers (`view`, `?`) and `@attr(...)` struct fields as methods

**Status:** open · **Severity:** correctness (rejects valid yasc code at every level) · **Found:** 2026-12-16 (review of `ms_feed`) · **Reported by:** Antigravity, 2026-12-16

## Summary

Inside a yasc `struct`/`union`, `ms_feed` treats any token `>= TOK_UIDENT` immediately before `'('` as a method's name unless excluded by a short whitelist. Function-pointer fields qualified with `view` or `?` (`int *view (*fp)(void);`, `int *? (*fp)(void);`) and fields carrying `@deprecated("...")` (`@deprecated("old") int x;`) have `TOK_view`, `TOK_maybe`, or `deprecated` (`>= TOK_UIDENT`) right before `'('`, so `ms_feed` / `yasc_method_member` rewrite them as `TAG__<tok>` methods and drop the fields.

## Reproducer

`out/t05e_ms_view_fnptr.c` (also `out/t05f_ms_maybe_fnptr.c`, `out/t05h_ms_deprecated_field.c`):
```c
#pragma yasc
#include <stdio.h>

static int gv = 11;
static int *view fn(void) { return &gv; }

typedef int *view (*fp_t)(void);
fp_t g_fp = fn;

struct S {
  int *view (*fp)(void);
};

int main(void)
{
  struct S s = { fn };
  printf("%d\n", *s.fp());
  return 0;
}
// expect: 11
```
- At file scope (`fp_t`), `int *view (*fp)(void)` and `int *? (*fp)(void)` compile cleanly.
- Inside `struct S`, `tcc -O0` (judge verdict `error`):
  - `t05e_ms_view_fnptr.c`: `too many initializers`, `error: field not found: fp`
  - `t05f_ms_maybe_fnptr.c`: `too many initializers`, `error: field not found: fp`
  - `t05h_ms_deprecated_field.c`: `too many initializers`

## Root cause

Pass: none (front end). `source/frontend/gen/decl/method.c:ms_feed` (lines 266-274):

```c
      int qualifier = (m->prev == TOK_borrows && m->prev2 != TOK_view && m->prev2 != TOK_owned) ||
                      (m->prev == TOK_takes && m->prev2 != TOK_view) || m->prev == TOK_owned ||
                      m->prev == TOK_c_api;
      if (!m->no_name && !m->name && !qualifier && m->prev >= TOK_UIDENT && m->prev2 != TOK_STRUCT &&
          m->prev2 != TOK_UNION && m->prev2 != TOK_ENUM && !ms_type_name(m->prev))
      {
        m->name = m->prev;
        *name_now = 1;
      }
```

In `tcctok.h`, `TOK_view` (line 475), `TOK_maybe` (`"?"`, line 478), and identifier names after `'@'` (e.g. `deprecated`) are all `>= TOK_UIDENT` (`TOK_DEFINE`, line 96). None of `m->prev == TOK_view`, `m->prev == TOK_maybe`, or `m->prev2 == '@'` are excluded here, so `'('` of `(*fp)` or `@deprecated("old")` triggers `m->name = m->prev`.

Missing condition: `ms_feed` must not treat yasc pointer qualifiers (`TOK_view`, `TOK_maybe`, `TOK_maybe_gone`) or `'@'`-prefixed declaration words (`m->prev2 == '@'`) as a method name before `'('`.

## Regression lock

None.

## Likely fix

In `ms_feed` (and check `m->prev2 == '@'` before `(`), add `m->prev == TOK_view || m->prev == TOK_maybe || m->prev == TOK_maybe_gone` to `qualifier` (or exclude them in the `if`) and add `m->prev2 != '@'` to the name condition.

**Fix complexity:** S
