# `#pragma comment(option, "-b")` crashes tcc on the first global, static or string literal

**Status:** open · **Severity:** correctness (rejects valid code: compiler segfault) · **Found:** 2026-12-08 (Sonnet review of `gv`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Turning bounds checking on with `#pragma comment(option, "-b")` inside the source makes armv8m-tcc segfault as soon
as it allocates static data (a global, a static, a string literal). The same program with `-b` on the command line
compiles.

## Reproducer
```c
#pragma comment(option, "-b")
const char *f(void) { return "x"; }
```
`armv8m-tcc -ccompat -w -O0 -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c x.c -o x.o`

| build | result |
|---|---|
| tcc -O0, -O1, -O2 with the pragma | Segmentation fault (exit 139) |
| tcc -O0 `-b` on the command line, no pragma | compiles |
| `const char *s = "x";` or `int a[2]; int *f(void){return a;}` with the pragma | Segmentation fault |
| pragma, no static data (`int f(int *p,int n){return p[n];}`) | compiles |

`out/bc.c` (judge: `error`, segfault in the make step) is the program that found it.
gdb: `#0 decl_initializer_alloc` ← `unary_primary` ← `expr_cond` ← ... ← `gen_function`.

## Root cause
Pass: none (front end / driver).
`source/obj/tccelf.c:77-82` creates `bounds_section` only when `s->do_bounds_check` is already set when the ELF
sections are made. `source/frontend/tccpp.c:5044-5046` applies `#pragma comment(option, ...)` with
`tcc_set_options` later, which sets `do_bounds_check` without creating the section. `source/frontend/gen/init/alloc.c:655`
then takes `bcheck = 1` and line 1091 calls `greloca(bounds_section, ...)` with a NULL section (the NULL section is an
inference from the code; gdb shows the fault in `decl_initializer_alloc`).

Missing condition: bounds checking may only be in effect when its sections exist.

## Regression lock
none

## Likely fix
Create `.bounds` lazily (when `bcheck` is first needed, or in the pragma handler when `do_bounds_check` turns on), or
refuse `-b` in `#pragma comment(option)` with a diagnostic.

**Fix complexity:** S
