# `defer_static_data` drops the C dialect inside `#pragma tcc c_begin` in a yasc file, rejecting valid C initializers at `-O1`+

**Status:** open · **Severity:** correctness (rejects valid code at -O1, -O2, -Os) · **Found:** 2026-12-16 (review of `defer_static_data`) · **Reported by:** Antigravity, 2026-12-16

## Summary

In a `#pragma yasc` file, a file-scope `static` object defined inside a `#pragma tcc c_begin` ... `#pragma tcc c_end` section has its initializer deferred at `-O1`+ without saving `tcc_state->yasc == 0`. At the end of the TU, `define_deferred_data` restores the file's yasc dialect (`1`) and rejects valid C initializers such as `(int *)0x1000`.

## Reproducer

`out/t15_c_begin_defer_static.c`:
```c
#pragma yasc
#include <stdio.h>

#pragma tcc c_begin
static int *c_ptr = (int *)0x1000;
static int c_arr[] = { 10, 20 };
#pragma tcc c_end

int main(void)
{
  printf("%d %d\n", c_ptr != 0 ? 1 : 0, c_arr[1]);
  return 0;
}
// expect: 1 20
```
- `tcc -O0`: `1 20`
- `tcc -O1`, `-O2`, `-Os` (judge verdict `hit`): compile error

## Root cause

Pass: none (front end, `-fdrop-unused-statics` enabled at `-O1`+). `source/frontend/gen/decl/decl.c:defer_static_data` (lines 1988-2006) saves `d->filename` and calls `skip_or_save_block(&init)` without checking `dialect != file_dialect || dialect != tcc_yasc_file(...)` or calling `tok_str_lead_yasc(init, tcc_state->yasc)` (unlike `save_function_body` at lines 1065-1078). When `define_deferred_data` (`decl.c:2033`) calls `tccpp_setfile_replay(d->filename)`, `tcc_state->yasc` is set to `1`, so the C initializer is parsed under yasc rules.

Missing condition: `defer_static_data` must preserve the declaration's `yasc` dialect across the end-of-TU replay (via `tok_str_lead_yasc` or storing `dialect` in `DeferredData`, and restoring `tcc_state->yasc` after replay).

## Regression lock

None.

## Likely fix

Record `const int dialect = tcc_state->yasc;` and `file_dialect` before `skip_or_save_block(&init)` in `defer_static_data`, prepend `tok_str_lead_yasc(init, dialect)` when `dialect != file_dialect || dialect != (s1->nb_yasc_files && tcc_yasc_file(s1, d->filename))` (and save/restore `tcc_state->yasc` around `define_deferred_data` / `check_dropped_deferred_data`), mirroring `save_function_body`.

**Fix complexity:** S
