# TCC_IR_SAVE writes a typedef name of an anonymous enum inside a function-pointer type

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-10 (Sonnet review of `tir_decl_str`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tir_decl_str` replaces an enum by the integer it is only for the outermost type (and for the
parameters of a top-level function type). A pointer to function, or an array of pointers to
function, whose parameter is an enum keeps the typedef name `color_t`; the saved file never declares
that name, so the `TCC_IR_SAVE` output is rejected by the loader.

## Reproducer
Judged program `out/b2.c` (`// judge: tir`):
```c
#include <stdio.h>
typedef enum { RED, GREEN = 5 } color_t;
static int (*tab[2])(color_t, int);
__attribute__((noinline)) int f(color_t c, int k) { return (int)c + k; }
__attribute__((noinline)) int g(int x) { tab[0] = f; return tab[0](x ? GREEN : RED, 1); }
int main(void) { printf("%d\n", g(1)); printf("%d\n", g(0)); return 0; }
```
The saved `g.c`, line 2, reads `static int (*tab[2])(color_t, int);` while the function `f` is
written as `extern int f(unsigned int, int);`.

| build | saved g.c compiled back |
|---|---|
| hosts (gcc, clang) | build and run the C program: `6` / `1` |
| tcc -O0 save | `g.c:2: error: identifier expected` |
| tcc -O1 save | `g.c:2: error: identifier expected` |
| tcc -O2 save | `g.c:2: error: identifier expected` |
| tcc -Os save | `g.c:2: error: identifier expected` |

Judge verdict `hit`, tir `rejected`, level O0, function g. `out/a1.c` (`typedef int (*fn_t)(struct
node *, color_t, ...); static fn_t tab[2];`) gives the same in `main.c`: line 40, `static int
(*tab[2])(struct node *, color_t, ...);`, `error: invalid type`.
With one parameter only (`out/b1.c`, `static int (*tab)(color_t);`) the file is written the same
way, `static int (*tab)(color_t);`, but loads: `(color_t)` parses as an old-style identifier list,
so the reload silently gives tab another type (judged `same`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_decl_str` (294). The enum is stripped at 321-322
only from `c.t` of the type given; the else branch hands a PTR (or ARRAY of PTR) to FUNC to
`type_to_str` (323), which spells the parameters itself, with the typedef name. Only the FUNC branch
(300-318, recursion at 308 and 317) spells parameters with `tir_decl_str`.
Missing condition: no enum type spelled anywhere inside the declaration may use its (typedef) name.

## Regression lock
none

## Likely fix
Make the PTR/ARRAY-of-FUNC case recurse like the FUNC branch (build the declarator, reach the
function, spell its parameters with `tir_decl_str`), or have `type_to_str` (in its C-only mode)
spell every enum as its integer type.

**Fix complexity:** M
