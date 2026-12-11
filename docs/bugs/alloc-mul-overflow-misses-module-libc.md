# `-Walloc-mul-overflow` is silent for `malloc` / `realloc` imported from the yasc libc module

**Status:** open, not root-caused · **Severity:** missing diagnostic · **Found:** 2026-12-03 (fresh-clone `make test`, `test_yasc_member_overwrite.py::grown_element`) · **Reported by:** Claude Opus 5.5

## Summary

The by-name check (`objsize.c:check_alloc`, warning text "the size argument of 'malloc' is a multiplication that
may overflow") fires when `malloc` / `realloc` come from a C declaration. That includes a plain prototype and
a `#pragma yasc` header on `-isystem`. It does not fire when they come from the installed libc yasc module
(rootfs `stdlib.ymi`, which `#include <stdlib.h>` in a `.yc` file imports).

## Reproducer

```c
/* m.yc */
#include <stdlib.h>
void *g(void *?owned p, __SIZE_TYPE__ n) { return realloc(move(p), n * 8); }
void *h(__SIZE_TYPE__ n) { return malloc(n * 8); }
```

| how libc is declared | warnings |
|---|---|
| `armv8m-tcc -c -Wall m.yc` (build_rootfs cross, rootfs module) | none |
| `-isystem tests/ir_tests/yasc_libc` (same contracts as a header) | both, realloc and malloc |
| plain C prototypes | both |

## Root cause

Not established. The candidates are `objsize.c` around line 1017. Either `obj_fn_named(name)` does not match the
module symbol (namespaced name, or the `VT_STATIC` / `no_builtin_funcs` gate), or the module declaration takes the
`f` path without `alloc_size_a`, so `oc->size_a` stays 0 and `mul_risky` is never consulted.

## Likely fix

Make the module-imported `malloc` / `realloc` / `calloc` reach the same `obj_fn_named` entry as the header ones.
Regression test: the reproducer above against the rootfs module, plus a module-only variant in tests/ir_tests.
`test_yasc_member_overwrite.py` uses `-isystem yasc_libc` since 2026-12-03, so it no longer depends on this.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: cause not isolated: the gate is in objsize.c check_alloc / obj_fn_named, but making a module-imported malloc carry alloc_size attributes probably touches the yasc module import in frontend/gen/builtin and the symbol lookup, and it must be established first.)
