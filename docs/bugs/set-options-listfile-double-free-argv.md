# `tcc_set_options` with `@listfile` leaves `s->argv` dangling and aborts in `tcc_delete`

**Status:** open · **Severity:** crash (`free(): invalid pointer` / double-free abort in compiler) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When `tcc_set_options` (via `#pragma comment(option, "...")` or `-run "..."`) parses an `@listfile` argument alongside another option, `args_parser_listfile` stores the newly allocated `argv` pointer into `s->argv` and `s->argc` and returns it in `*pargv`/`*pargc`. `tcc_set_options` then calls `dynarray_reset(&argv, &argc)`, freeing `s->argv` while leaving `s->argv` non-NULL and `s->argc` non-zero, so `tcc_delete` frees it a second time and aborts.

## Reproducer

`out/p3_set_options_listfile_uaf.c`:

```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "@/dev/null -Wall")
#endif
__attribute__((noinline)) int f(int x)
{
  return x + 1;
}
int main(void)
{
  printf("%d\n", f(41));
  return 0;
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2` / `clang -O2` | prints `42` (rc 0) |
| `armv8m-tcc -c` (`-fno-pic -mno-sb-relative-got`, or judge `error` at `-O0`) | `free(): invalid pointer` / `Aborted (core dumped)` (exit 134) |

## Root cause

Pass: none (driver option parsing).
In `source/driver/libtcc.c`:
- `tcc_set_options` (lines 5424-5432) builds a temporary local `argv` (`args_parser_make_argv`), calls `tcc_parse_args(s, &argc, &argv, 0)`, and frees `argv` with `dynarray_reset(&argv, &argc)`.
- `args_parser_listfile` (lines 4663-4664) assumes `*pargv` is `s->argv`, calls `dynarray_reset(&s->argv, &s->argc)`, and assigns `*pargc = s->argc = argc, *pargv = s->argv = argv;`.

After `tcc_set_options` calls `dynarray_reset(&argv, &argc)`, `s->argv` is a dangling pointer with `s->argc > 0`, which `tcc_delete` (`libtcc.c:2842`) passes to `dynarray_reset(&s1->argv, &s1->argc)`. (Similarly, if `tcc_parse_args` advances `*pargv` by `arg_start > 0`, `tcc_set_options` passes an interior pointer to `dynarray_reset`.)

Missing condition: `tcc_set_options` and `args_parser_listfile` must not alias `tcc_set_options`'s temporary `argv` with `s->argv`/`s->argc` (and `tcc_set_options` must free the base `argv` allocation rather than a shifted `*pargv`).

## Regression lock

none

## Likely fix

In `args_parser_listfile`, free `*pargv` when `*pargv != s->argv` instead of `s->argv` and only update `s->argv`/`s->argc` when `*pargv == s->argv` (or `optind > 0`); in `tcc_set_options`, avoid exposing `s->argv` to `dynarray_reset` and keep the original base `argv` pointer if `tcc_parse_args` shifts `*pargv`.

**Fix complexity:** S
