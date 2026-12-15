# `elem_converts` ignores yasc pointer qualifiers (`?`, `owned`, `view`, `restrict`) on slice elements

**Status:** open · **Severity:** missing diagnostic (`-Wlifetime` / `-Wmaybe-null`) · **Found:** 2026-12-15 (local review of `yasc_slices__elem_converts_6`) · **Reported by:** Antigravity

## Summary

`elem_converts` checks only `compare_types(d, s, 1)` and C `VT_CONSTANT | VT_VOLATILE` qualifiers when converting between slice element types or array-to-slice assignments. All yasc pointer qualifiers (`YASC_MAYBE` `?`, `YASC_OWNED`, `YASC_VIEW`, `YASC_RESTRICT`, `YASC_BORROWS`) stored on `Sym.yasc` are ignored, allowing a nullable-pointer slice (`[]const char *?view`) to convert silently to `[]const char *view`, and a `view` pointer array (`int *arr[1]`) to convert silently to `[]int *owned`.

## Reproducer

Tested with `review_pipeline.py eval` (verdict `o0`) and `armv8m-tcc -fno-pic -mno-sb-relative-got -Wlifetime -c`:

```c
// diag: -Wlifetime
#pragma yasc

static __attribute__((noinline)) int first_ch([]const char *view s)
{
  return s[0][0];
}

int main(void)
{
  const char *?arr[2] = {"ok", nullptr};
  []const char *?view s = arr;
  return first_ch(s); // expect-warning: may be null
}
```

And the `view` -> `owned` slice conversion:

```c
// diag: -Wlifetime
#pragma yasc
void free(void *);

static __attribute__((noinline)) void take_owned([]int *owned s)
{
  free(s[0]);
}

int main(void)
{
  int x = 1;
  int *arr[1] = {&x};
  take_owned(arr); // expect-warning: owns nothing
  return 0;
}
```

- Actual (`armv8m-tcc -Wlifetime -c`): exit `0`, zero warnings on both files.
- Expected: `-Wlifetime` diagnostic (`may be null` and `owns nothing`).

## Root cause

`source/frontend/gen/expr/yasc_slices.c:237-242` (`elem_converts`), called by `yasc_slice_assign` (`yasc_slices.c:265,270`):

`compare_types(d, s, 1)` ignores yasc pointer qualifiers on `Sym.yasc`, and `yasc_inner_maybe_check` / `yasc_verify_assign` in `assign_check.c` only inspect `VT_PTR` assignments whereas slices have `VT_LLONG`.

## Regression lock

none.

## Likely fix

In `elem_converts`, when `d` and `s` are pointers (`(d->t & VT_BTYPE) == VT_PTR`), enforce yasc pointer-qualifier compatibility (`YASC_MAYBE`, `YASC_OWNED` vs `YASC_VIEW`, `YASC_RESTRICT`, `YASC_BORROWS`, recursively for nested pointers if needed) using the same rules as `assign_check.c`.

**Fix complexity:** S
