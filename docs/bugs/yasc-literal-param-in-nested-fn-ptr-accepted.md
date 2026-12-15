# `literal` parameter inside nested function pointer types is silently accepted (`yasc_literal_params_check`)

**Status:** open · **Severity:** missing diagnostic · **Found:** 2026-12-15 (local review of `module__yasc_check_type_15`) · **Reported by:** Antigravity

## Summary

`yasc_literal_params_check` only scans the top-level parameter list of a `VT_FUNC` declaration and is only called for top-level `VT_FUNC` declarators (`decl.c:2600`). Nested function-pointer return types, callback parameters, variables, typedefs, and struct fields containing a `literal` parameter are silently accepted.

## Reproducer

Tested with `review_pipeline.py eval` (verdict `o0`) and `armv8m-tcc -fno-pic -mno-sb-relative-got -Wall -fsyntax-only`:

```c
// diag: -Wall
#pragma yasc
void (*h(void))(literal int x); // expect-error: literal
void g(void (*cb)(literal int x)); // expect-error: literal
```

- Expected: error `'literal' is only a constexpr function's parameter` on both lines.
- Actual (`armv8m-tcc -Wall -fsyntax-only`): exit `0`, zero diagnostics.

## Root cause

`source/frontend/gen/decl/module.c:2088-2095` (`yasc_literal_params_check`) and `source/frontend/gen/decl/decl.c:2600`:

- `yasc_literal_params_check` iterates `for (Sym *pa = type->ref->next; pa; pa = pa->next)` without recursing into `pa->type` or the return type `type->ref->type`, and returns immediately if `(type->t & VT_BTYPE) != VT_FUNC`.
- `decl.c:2600` also skips calling `yasc_literal_params_check` when `ad.yasc_constexpr` is set (missed on nested callback parameter types) or for non-`VT_FUNC` declarations (function-pointer variables, typedefs, struct fields).

## Regression lock

none.

## Likely fix

Make `yasc_literal_params_check` walk recursively through `VT_PTR` and `VT_FUNC` (checking `type->ref->type` and every parameter's `pa->type`, checking `pa->yasc & YASC_PARAM_LITERAL` when inside any nested `VT_FUNC` or non-`constexpr` top-level `VT_FUNC`), and invoke it unconditionally in `decl.c` / `struct.c`.

**Fix complexity:** S
