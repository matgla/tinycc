# C headers written from yasc headers (`tcc -yasc-c-header`)

A library's header is written once, in yasc. `tcc -yasc-c-header yasc/x.h -o x.h`
writes the regular C header that gcc, clang and tcc's C units read. Nobody edits
the C header; yasos libc commits both and checks them in CI (`make headers` /
`make headers-check` in libs/libc, where both live in `include/`: the sources
in `include/yasc/`, the C headers beside them).

Why: before, each libc function with a yasc contract was declared twice, once in the
C header (GCC attributes) and once in `sys/yasc/<h>.h`, and nothing compared the
two. They drifted: `<dirent.h>` said `opendir` is released by `closedir`, the yasc
twin said `free`, so every yasc unit that included it failed with a redeclaration
error.

## Layout

- `yasc/x.h`: the source. It starts with `#pragma yasc`, so every file that
  includes it reads it as yasc. A tree with headers in subdirectories mirrors them:
  `yasc/sys/socket.h` gives `sys/socket.h`.
- `x.h`: written by the tool. A yasc unit (`__YASC__`) includes the source, so it
  gets the yasc declarations themselves. Everything else gets the translation:

```c
/* Written by `tcc -yasc-c-header` from yasc/x.h: edit that file, not this one. ... */
#ifdef __YASC__
#include "yasc/x.h"          /* "../yasc/sys/x.h" from sys/: found next to it, whatever the -I */
#else
... the translation ...
#endif /* __YASC__ */
```

The source's leading comment block (the license) stays above the banner. The tool
writes the file only when its bytes change, so it never touches a header's mtime
for nothing.

## What the source may contain

| In the yasc header | In the C header |
|---|---|
| `#pragma yasc` | left out |
| `#pragma tcc c_begin` ... `#pragma tcc c_end`: a regular-C section, for declarations nobody annotated yet (a plain pointer is an error in yasc) | the section as written, without the two lines |
| `#ifdef __YASC__` ... `#else` ... `#endif` (also `#if defined(__YASC__)`, `#ifndef __YASC__`): what only yasc can say (slices, yasc inline functions) | the `#else` part only |
| other preprocessor lines | as written; in a `#define` body the yasc words are left out and `nullptr` becomes `((void *)0)` |
| `owned`, `owned(D)`, `view`, `?`, `drop`, `borrows(...)`, `takes(...)`, `in`/`out`/`inout` (also `inout` before a function's type), `[?]` / `[owned]` in a parameter's brackets | left out (`T *view s` reads `T *s`) |
| a view result | as written: C's standard prototypes differ (`char *strerror`, `const char *gai_strerror`), so its `const` is the C header's; with `c_api(T)`, `__yl_c_api(0, ...)` says the yasc type, read-only on every level unless `inout` is before the type |
| a parameter `T p[?:0]` (NUL inside the buffer) | `T p[]` and `__yl_cstr(N)` |
| a parameter `T p[n]` / `T p[?n]`, n another parameter (before or after p) | `T *p` (C has no `void p[n]`, nor a bound declared later) and `__yl_access(mode, N, n's N)`: `read_only` for const elements, `write_only` for `out`, else `read_write` -- the checks a yasc caller gets |
| a result `T *owned(D) ...` (`owned` alone: `free`) | `__yl_dealloc(D, N)`, N: D's `drop` parameter when D is declared above in the same header, else 1 |
| `c_api(T)` after a `*` (docs/yasc_c_api.md) | T in place of what is left of it; on a prototype also `__yl_c_api(n, yasc type)`, n 0 the result, else parameter n |
| a struct member `T *view m` / `T *?view m` | `T *m __yl_view` / `__yl_view_maybe` |
| an `in` parameter (no `inout` / `out` / `drop`, a pointer not `owned`, no `c_api(...)`), also a function pointer's | the `const` it lacks on the first level it points to: `char *s` reads `const char *s`, `char **pp` `char *const *pp`, `char *argv[]` `char *const argv[]`. yasc makes every level const, but C converts `char **` to `char *const *` and no further, so the C header says the first level only (and `__yl_c_api` the whole type). A yasc header therefore leaves out the `const` an `in` parameter implies (`-Wredundant-const`), and its C header stays the same |
| attributes written on a declaration (`__yl_nonnull(1)`, `__yl_alloc_size(2)`, `__yl_malloc`, ...) | as written, before the derived ones |

The derived attributes are `<sys/_attrs.h>` macros, so gcc, clang and older tcc
get what each of them understands. If the source does not include that header,
the tool adds `#include <sys/_attrs.h>`.

## `nonnull`: derived from `?`

Nullability is said once, in yasc: a pointer parameter without `?` is never
null, and `?` (`char *?s`, `int a[?n]`, a function pointer `(*?cb)`) is where
null is allowed. The C header says the same to C callers: every pointer
parameter without `?` goes into `__yl_nonnull(...)` (a module's header writes
`__attribute__((__nonnull__(...)))`), so gcc and tcc warn on a null argument.
No `__yl_nonnull` is written in yasc - not in a yasc header, not in a module.

- A function defined to take null says `?` on that parameter: `getline` and
  `getdelim` (`lineptr`, `n`: EINVAL), `sigaction` (`act`, `oact`),
  `sigprocmask` (`set`, `oset`), `poll` (`fds` with nfds 0), `system(NULL)`,
  `realpath(NULL, ...)`. Its body then has to test it (the checker holds it
  to that), and gcc keeps those tests: a C `nonnull` lets gcc delete a
  callee's null checks, which is why a parameter that takes null must say `?`.
- Regular C keeps writing `__yl_nonnull(...)` itself: a `#pragma tcc c_begin`
  region and the `#else` arm of `#ifdef __YASC__` have no `?` to read, so
  nothing is derived there.
- `returns_nonnull` is still not derived (`asctime` may return null on
  overflow): the source writes `__yl_returns_nonnull` where it holds.

## Errors (exit 1, nothing written)

- a yasc slice (`[]T`, `[:0]T`) outside `#ifdef __YASC__`: C has no form for it;
- a yasc statement (`defer`, `try`, `unsafe`, ...) in an inline function's body
  outside `#ifdef __YASC__`;
- a preprocessor line inside a declaration that has yasc words (split it);
- `#elif` right after a `__YASC__` condition (write `#else`);
- a declaration without its `;`, a `c_begin` without its `c_end`, a conditional
  without its `#endif`;
- an input that is not under a directory named `yasc` (the C header includes the
  source by that path).

## The dialect sections across `#include`

`#pragma tcc c_begin` / `c_end` set the dialect of the rest of the file (the file's
own flag, as `#pragma yasc` does), so an `#include` inside a C section returns to
C. The pragma also takes effect when the parser reads it in the lookahead past a
saved body, e.g. right after a header full of `static inline` functions. Before
2026-11-26, both cases fell back to yasc, so the section's plain pointers became
errors (`test_yasc_c_header.py::test_c_section_survives_an_include`).

Tests: `tests/ir_tests/test_yasc_c_header.py`. The tool is `source/driver/yasc_cheader.c`.
