# Exported `struct`/`union` with a bit-field of a private `enum` is accepted (`yasc_check_type`)

**Status:** open · **Severity:** missing diagnostic (produces broken module `.ymi` / header) · **Found:** 2026-12-15 (local review of `module__yasc_check_type_15`) · **Reported by:** Antigravity

## Summary

`yasc_check_type` checks `IS_ENUM(t->t)` to reject private (or `export private`) enums inside `export public` struct/union members, but misses enum bit-fields because `struct_decl` strips `VT_ENUM` and sets `VT_BITFIELD` while leaving `t->ref` pointing to the enum `Sym`. Such exported structs pass without a diagnostic and fail to compile in any consuming module or `-fmodule-header` user.

## Reproducer

Tested with `review_pipeline.py eval` (verdict `o0`) and `armv8m-tcc -fno-pic -mno-sb-relative-got -Wall -fsyntax-only`:

```c
// diag: -Wall
#pragma yasc
module p_enum_bitfield;
enum PrivE { A = 1, B = 2 };
export public {
  struct Pub {
    enum PrivE e : 3;
  }; // expect-error: private
}
```

And the `export private` variant:

```c
// diag: -Wall
#pragma yasc
module p_enum_bitfield_priv_only;
export private {
  enum PrivE { A = 1, B = 2 };
}
export public {
  struct Pub {
    enum PrivE e : 3;
  }; // expect-error: export private
}
```

- Expected: compile error (`exported 'Pub' uses enum PrivE, which is private` / `'PrivE', which is in 'export private'`).
- Actual (`armv8m-tcc -Wall -fsyntax-only`): exit `0`, zero diagnostics.

## Root cause

`source/frontend/gen/decl/module.c:936-967` (`yasc_check_type`):

`source/frontend/gen/decl/struct.c:1095` encodes bit-fields by setting `VT_BITFIELD` and clearing `VT_ENUM` from `type1.t`, keeping `type1.ref` pointing to the enum `Sym`. `yasc_check_type` tests `if (IS_ENUM(t->t))` (`module.c:955`), which evaluates to `0` for `enum PrivE e : 3`.

## Regression lock

none.

## Likely fix

In `yasc_check_type`, also check `(t->t & VT_BITFIELD) && t->ref && IS_ENUM(t->ref->type.t)` (alongside `IS_ENUM(t->t)`) so bit-fields of private or `export private` enums are diagnosed identically.

**Fix complexity:** S
