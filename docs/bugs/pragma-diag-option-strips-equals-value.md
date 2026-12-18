# `diag_option` strips `=...` unconditionally: `#pragma GCC diagnostic warning "-Warray-bounds=0"` enables `-Warray-bounds`

**Status:** open · **Severity:** wrong diagnostic (false warning on `=0`; missing diagnostic on `=2`) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`diag_option` strips any `=...` suffix before looking up the option name in `options_W`. Consequently, `#pragma GCC diagnostic warning "-Warray-bounds=0"` turns `-Warray-bounds` ON (emitting false warnings) instead of leaving it off/unsupported, `#pragma GCC diagnostic warning "-Warray-bounds=2"` fails to set `array_bounds_level = 2`, and suffixed names such as `"-Wall=1"` or `"-Wunused=1"` silently match the base option without `-Wunsupported` or group expansion.

## Reproducer

`out/p4_pragma_ab_zero.c` (`// diag:`):

```c
// diag:
#pragma GCC diagnostic warning "-Warray-bounds=0"
__attribute__((noinline)) int f(void)
{
  int a[2] = {1, 2};
  return a[5];
}
int main(void)
{
  return f();
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -c` | no warning (rc 0) |
| `armv8m-tcc -O0, -O1, -O2, -Os` (judge `o0`) | `6: warning: array subscript 5 is above array bounds of 'int[2]'` (rc 0) |

(Similarly, `#pragma GCC diagnostic warning "-Warray-bounds=2"` on a non-constant out-of-bounds index warns under `gcc -O2 -c` and is silent under `armv8m-tcc`.)

## Root cause

Pass: none (pragma diagnostic option lookup).
In `source/driver/libtcc.c`:
- `diag_option` (lines 4220-4229) slices `name` at `strchr(name, '=')` for every option without checking whether the option accepts `=N` or inspecting the value after `=`.
- `tcc_pragma_diagnostic` (lines 4280-4306) writes `value` (`WARN_ON | WARN_NOE` for `warning`) directly to `*(unsigned char *)s1 + p->offset`, ignoring the `=0` / `=2` value.

Missing condition: `diag_option` / `tcc_pragma_diagnostic` must only accept `=...` on parameterized `-W` options and must apply or validate the level/limit (or reject `=0` / non-parameterized `=...` as unknown/ignored).

## Regression lock

none

## Likely fix

Restrict `=`-stripping in `diag_option` (or handle parameterized limit/level options in `tcc_pragma_diagnostic`), rejecting `=...` on non-parameterized options (`all`, `unused`, etc.) with `-Wunsupported` and handling `=0` / `=1` / `=2` levels in `tcc_pragma_diagnostic`.

**Fix complexity:** M
