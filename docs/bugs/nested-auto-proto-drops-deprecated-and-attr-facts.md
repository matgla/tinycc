# `auto` nested function prototype drops `__attribute__((deprecated))` and `nested_auto_adopt` overwrites `s->a`

**Status:** open · **Severity:** correctness (missing diagnostic / dropped symbol flags) · **Found:** 2026-12-16 (review of `merge_symattr`) · **Reported by:** Antigravity, 2026-12-16

## Summary
An `auto` forward prototype of a GNU nested function with `__attribute__((deprecated))` produces no `-Wdeprecated-declarations` warning on uses before or after the nested function's definition.

## Reproducer
`out/m5.c` (judge verdict `o0`):
```c
// diag: -Wdeprecated-declarations
#include <stdio.h>

int main(void) {
    auto int f(int x) __attribute__((deprecated));
    int (* volatile p)(int) = f; // expect-warning: deprecated
    int f(int x) { return x + 1; }
    printf("%d %d\n", p(3), f(4)); // expect-warning: deprecated
    return 0;
}
```
| compiler | output |
|---|---|
| expected (`// diag: -Wdeprecated-declarations`) | `6: warning: deprecated` / `8: warning: deprecated` |
| tcc -O0 | empty (no warnings) |

## Root cause
Pass: none (front end).
- `source/frontend/gen/decl/decl.c:3121-3124` (`nested_auto_proto` followed by `goto constexpr_done;`) skips `attr_apply_decl_facts(sym, &ad)` at `decl.c:3134`, so `deprecated` (and other `SymLocalFacts` attributes) on the `auto` prototype are never recorded.
- In addition, `source/frontend/gen/decl/decl.c:2286-2289` (`nested_auto_adopt`) calls `merge_symattr(&ad->a, &s->a); s->a = ad->a; s->a.nested_func = 1;` — merging into the temporary `ad->a` and overwriting `s->a` instead of merging `ad->a` into `s->a` — which clears `s->a.attr_facts` and `s->a.addrtaken` because `merge_symattr` (`source/frontend/gen/sym/attr_merge.c:27-52`) does not copy those per-symbol flags. (The nested function definition path `decl.c:2727-2957` also breaks out before `decl.c:2977`'s `attr_apply_decl_facts`.)
- Missing condition: `attr_apply_decl_facts` must run for `auto` nested prototypes and nested function definitions, and `nested_auto_adopt` must preserve `s->a`'s per-symbol flags (`attr_facts`, `addrtaken`) by merging `ad->a` into `s->a` rather than overwriting `s->a` with `ad->a`.

## Regression lock
None.

## Likely fix
Call `attr_apply_decl_facts` in `nested_auto_proto` and after `nested_auto_adopt` / `nested_func_sym`, and change `nested_auto_adopt` (`decl.c:2286-2289`) to `merge_symattr(&s->a, &ad->a)` without overwriting `s->a` with `ad->a`.

**Fix complexity:** S
