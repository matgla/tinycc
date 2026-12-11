# `__attribute__((constructor(N)))` / `destructor(N)` with a priority is rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `elf_output_file`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC and clang accept an optional priority on `constructor` and `destructor` (101..65535; lower runs first for
constructors, last for destructors). tcc's attribute parser takes the bare name only and leaves the `(`, so every
declaration with a priority is a syntax error. Code using priorities (newlib-style init ordering, many libraries)
does not compile.

## Reproducer
`out/ctor_prio.c`:
```c
#include <stdio.h>
static int order[4], n;
__attribute__((constructor(300))) static void c1(void) { order[n++] = 2; }
__attribute__((constructor(101))) static void c2(void) { order[n++] = 1; }
__attribute__((destructor(200))) static void d1(void) { printf("d\n"); }
int main(void) { printf("%d %d\n", order[0], order[1]); return 0; }
```

| build | result |
|---|---|
| hosts (gcc, clang) | `1 2`, `d` |
| tcc -O0 (judge, `error`), -O1, with or without `-ccompat` | `error: ')' expected (got "(")` on lines 3, 4, 5 |

Also hit by `out/ctor.c` (this pack) and `tccelf_layout__sort_sections/out/b.c`.

## Root cause
Pass: none (front end attribute parser). source/frontend/gen/decl/attribute.c:672-677 (`parse_attribute`): the
`TOK_CONSTRUCTOR1/2` and `TOK_DESTRUCTOR1/2` cases set `func_ctor` / `func_dtor` and `break` without looking at
`tok == '('`. There is no field for a priority, and the constructor is emitted into the plain `.init_array` /
`.fini_array` (no `.init_array.NNNNN` section that the scripts' `SORT(.init_array.*)` would order).

Missing condition: an optional `( constant-expression )` after `constructor` / `destructor`, kept as the priority.

Related, not the same fix: docs/bugs/attribute-empty-parentheses-rejected.md (empty `()` after argument-less
attributes, same switch); consuming `()` does not handle a priority.

## Regression lock
none

## Likely fix
Parse `(expr_const())` after the two attributes, range-check 0..65535 (warn below 101 as gcc does), store it in the
function's attributes, and emit the pointer into `.init_array.%05d` / `.fini_array.%05d` (ELF) so the linker's
`SORT(.init_array.*)` orders it; without a script, sort these sections by name in the linker before the plain
`.init_array`.

**Fix complexity:** M
