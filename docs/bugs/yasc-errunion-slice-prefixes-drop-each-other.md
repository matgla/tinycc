# yasc: `![]T` is silently `!T`, and `[]!T` is silently `[]T`

**Status:** open · **Severity:** accepts-invalid (type silently changed) · **Found:** 2026-12-13 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An error union cannot hold a slice (`typedef []int S; !S f(void)` is refused). Written directly, `![]int` is accepted
and the `[]` is thrown away. In the other order, `[]!int` accepts an `int[1]` argument, so the `!` is thrown away.

## Reproducer
`out/y_es_diag.c` (judge verdict `o0`):
```c
#pragma yasc
// diag: -Wall
static ![]int get(void) // expect-error: an error union holds
{
  return 5;
}
int main(void)
{
  int v = get() catch 0;
  return v - 5;
}
```
| | result |
|---|---|
| expected | `error: ![]int: an error union holds void, an integer of at most 32 bits, a pointer, an enum or an error set` (what the typedef form says, `out/y_es_ctl.c`) |
| tcc -O0 | compiles, no diagnostic |

`out/y_se.c`, compiled with `armv8m-tcc -c`, exit 0, no diagnostic:
```c
#pragma yasc
static int f([]!int s) { int v = s[0]; return v; }
int main(void) { int a[1] = {5}; return f(a) - 5; }
```
The element is read as a plain `int`, without the `try` or `catch` an error union needs.

## Root cause
Pass: none (front end). source/frontend/gen/decl/btype.c: `btype_yasc_errunion` (lines 149-159) copies only `ytakes`
from the inner `ad1`, so `ad1.yslice` is lost; `btype_yasc_slice` (lines 124-129) wraps an inner `yslice` but ignores
`ad1.yasc & YASC_ERRUNION`. Reached from `parse_btype_body` lines 534 and 851.
Missing condition: a prefix the inner `parse_btype` recorded in `ad1` must be applied to the type or refused.

## Regression lock
none

## Likely fix
In `btype_yasc_errunion` wrap `ad1.yslice` as the slice helper does (the existing payload check then refuses it); in
`btype_yasc_slice` refuse `ad1.yasc & YASC_ERRUNION`.

**Fix complexity:** S
