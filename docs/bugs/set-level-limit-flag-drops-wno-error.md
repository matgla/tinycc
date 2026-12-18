# `set_level_flag` and `set_limit_flag` drop `WARN_NOE` from an earlier `-Wno-error=<opt>`

**Status:** open · **Severity:** wrong diagnostic (warning promoted to error under `-Werror`) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

Passing `-Wno-error=<opt>` before `-W<opt>=<N>` with `-Werror` causes `set_level_flag` (for `-Warray-bounds=N`, `-Wstringop-overflow=N`, `-Wformat-overflow=N`, `-Wformat-truncation=N`, `-Walloc-size-larger-than=N`) and `set_limit_flag` (for `-Wframe-larger-than=N`, `-Wstack-usage=N`) to discard the `WARN_NOE` bit when setting `WARN_ON`. As a result, `-Werror` turns the diagnostic into an error and fails the compilation instead of keeping it a warning.

## Reproducer

1. `out/p1_level_drops_noe.c` (`// diag: -Wno-error=array-bounds -Warray-bounds=2 -Werror`):

```c
// diag: -Wno-error=array-bounds -Warray-bounds=2 -Werror
__attribute__((noinline)) int f(int k)
{
  int a[2] = {1, 2};
  int i = k ? 5 : 6;
  return a[i]; // expect-warning: array subscript
}
int main(void)
{
  return f(1);
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -Wno-error=array-bounds -Warray-bounds=2 -Werror -c` | `warning: array subscript 5 is above array bounds of 'int[2]' [-Warray-bounds=]` (rc 0) |
| `armv8m-tcc -O0, -O1, -O2, -Os` (judge `o0`) | `6: error: array subscript [5, 6] is outside array bounds of 'int[2]'` (rc 1) |

2. `out/p2_limit_drops_noe.c` (`// diag: -Wno-error=stack-usage -Wstack-usage=8 -Werror`):

```c
// diag: -Wno-error=stack-usage -Wstack-usage=8 -Werror
__attribute__((noinline)) int f(int x)
{
  volatile int buf[16];
  buf[0] = x;
  return buf[0];
} // expect-warning: stack usage
int main(void)
{
  return f(1);
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -Wno-error=stack-usage=8 -Wstack-usage=8 -Werror -c` | `warning: stack usage is 24 bytes [-Wstack-usage=]` (rc 0; GCC requires `=8` on `-Wno-error=`, whereas TCC documents plain `-Wno-error=stack-usage`) |
| `armv8m-tcc -O0, -O1, -O2, -Os` (judge `o0`) | `7: error: stack usage of 'f' is 64 bytes, larger than 8 bytes` (rc 1) |

## Root cause

Pass: none (CLI option parsing).
In `source/driver/libtcc.c`:
- `set_level_flag` line 4514 writes `*w = err ? WARN_ON | WARN_ERR : (*w & WARN_ERR) | WARN_ON;`
- `set_limit_flag` line 4462 writes `*w = err ? WARN_ON | WARN_ERR : (*w & WARN_ERR) | WARN_ON;`

Unlike `set_flag` (line 4533-4535, which sets `mask = WARN_ERR | WARN_NOE`), both functions mask `*w` with `WARN_ERR` only and clear `WARN_NOE`. When `-Wno-error=<opt>` preceded `-W<opt>=N` and `-Werror` is active, `error1` (lines 1892-1905) promotes the warning to `ERROR_ERROR` because `wopt & WARN_NOE` is now 0.

Missing condition: `set_level_flag` and `set_limit_flag` must preserve `WARN_NOE` alongside `WARN_ERR` (`*w & (WARN_ERR | WARN_NOE)`) when enabling a warning without `error=`.

## Regression lock

none

## Likely fix

Change `*w & WARN_ERR` to `*w & (WARN_ERR | WARN_NOE)` at `source/driver/libtcc.c:4462` (`set_limit_flag`) and `source/driver/libtcc.c:4514` (`set_level_flag`).

**Fix complexity:** S
