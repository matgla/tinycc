# `tu_is_static_global_candidate` accepts a `static` `__attribute__((alias))` variable, deleting stores read through its target

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tu_is_static_global_candidate`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`tu_is_static_global_candidate` returns `1` for any `VT_STATIC` non-func, non-weak, non-dllimport, non-used, non-const, non-volatile symbol without checking whether the symbol is an `__attribute__((alias(...)))` of another symbol. When a `static` alias `g` targets an `extern` (or another `static`) object `target`, reads of `target` are not attributed to `g`, so `tcc_ir_tu_analyze_dead_statics` marks `g->a.tu_no_readers = 1` and `dead_static_store` deletes stores through `g` that write `target`.

## Reproducer

`out/a5_alias_static_of_extern.c` (judged `hit`; also `out/a10_alias_static_of_static.c`):
```c
#include <stdio.h>

int target = 1;
static int g __attribute__((alias("target")));

__attribute__((noinline)) void set_g(int v) {
    g = v;
}

__attribute__((noinline)) int get_target(void) {
    return target;
}

int main(void) {
    set_g(42);
    printf("%d\n", get_target());
    return 0;
}
```

| Build | Output |
| --- | --- |
| clang (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `42` |
| tcc -O1, tcc -O2, tcc -Os | `1` |

With `TCC_DISABLE_PASS=dead_static_store`, `a5_alias_static_of_extern.c` prints `42` at every level (`same`). (In `a10_alias_static_of_static.c` with a `static` target, `global_init` also folds reads of `target` per `global-init-ignores-alias-symbol.md`.)

## Root cause

`source/opt/flat/ipa/tu_func_summary.c`: `tu_is_static_global_candidate` (lines 89-110).

Missing condition: a symbol that is an `__attribute__((alias(...)))` of another symbol (or shares storage with an alias symbol) must not be treated as an isolated `static` dead-store candidate.

## Regression lock

none.

## Likely fix

Record an `is_alias` (or `alias_target`) flag on `Sym` when `apply_alias_attribute` runs (and propagate/reject it in `tu_is_static_global_candidate`), or resolve alias equivalence before `tcc_ir_tu_analyze_dead_statics` runs (currently `resolve_pending_aliases()` runs after `tcc_ir_tu_analyze_dead_statics()`) and skip any symbol with an alias.

**Fix complexity:** M
