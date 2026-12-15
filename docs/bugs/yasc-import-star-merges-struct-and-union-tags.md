# `yasc_tags_one_type` / `yasc_star_merge` treats a `struct` tag and a `union` (or `enum`) tag of the same name as one type

**Status:** open · **Severity:** wrong diagnostic / rejects-valid · **Found:** 2026-12-15 (local review of `module__yasc_tok_alias_reset_13`) · **Reported by:** Antigravity

## Summary

`yasc_tags_one_type` checks only that two tags share the same plain tag name and at least one is module-qualified, without verifying that they have the same tag kind (`struct` vs `union` vs `enum`). Because `yasc_star_merge` calls `yasc_tags_one_type` without pre-checking `type.t`, importing `*` from a module exporting `struct Foo` and another exporting `union Foo` merges them as one type, causing `struct Foo *p;` to fail with `error: redeclaration of 'Foo'` instead of reporting an `import *` ambiguity.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c` across three `.yc` units:

```c
// modA.yc
#pragma yasc
module modA;
export public {
  struct Foo;
  void takes_foo(struct Foo *p);
}
struct Foo { int x; };
void takes_foo(struct Foo *p) { (void)p; }

// modB.yc
#pragma yasc
module modB;
export public {
  union Foo { int a; };
}

// use.yc
#pragma yasc
import modA *;
import modB *;
void test(struct Foo *p) { takes_foo(p); }
```

- Actual (`armv8m-tcc -c use.yc`): `use.yc:4: error: redeclaration of 'Foo'`.
- Expected: `Foo` is reported as ambiguous across `modA` and `modB` (matching two complete `struct Foo` exports).

## Root cause

`source/frontend/gen/decl/module.c:3435-3450` (`yasc_tags_one_type`) and `3315` (`yasc_star_merge`):

`yasc_tags_one_type` compares `yasc_tag_plain(s1)` and `yasc_tag_plain(s2)` without checking `(s1->type.t & (VT_BTYPE | VT_STRUCT_MASK)) == (s2->type.t & (VT_BTYPE | VT_STRUCT_MASK))`. Other callers (`compare.c:582`, `yasc_tag_complete:3471`) pre-check `type.t`, whereas `yasc_star_merge:3315` relies on `yasc_tags_one_type` directly and replaces incomplete `modA.Foo` with `modB.Foo` (`union`).

## Regression lock

none.

## Likely fix

In `yasc_tags_one_type`, require `(s1->type.t & (VT_BTYPE | VT_STRUCT_MASK)) == (s2->type.t & (VT_BTYPE | VT_STRUCT_MASK))` (returning `0` when `struct`, `union`, and `enum` differ).

**Fix complexity:** S
