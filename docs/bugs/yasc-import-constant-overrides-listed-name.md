# yasc: a constant of another loaded module silently replaces a name imported by `:` or `*`

**Status:** open · **Severity:** correctness (wrong value, no diagnostic) · **Found:** 2026-12-08 (Sonnet review of `yasc_import_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An exported `constexpr` reaches every importer as a plain macro, whatever the import's form (`import M;`,
`import M as a;`, `import M: other_name;`). When another module's export of the same name is the one the file asks
for plainly (`import me: LIMIT;` or `import me *;`), the macro wins: the program reads the other module's constant,
with no ambiguity error. Two constants of one name with different values are refused at the second import, so only a
constant against a non-macro export (enumerator, variable, function) is hit.

## Reproducer
`me.yc`:
```c
module me export public {
  enum { LIMIT = 77 };
}
```
`ma.yc`:
```c
module ma export public {
  constexpr int LIMIT = 10;
  int a_get(void);
}
int a_get(void) { return 1; }
```
`mv.yc`:
```c
module mv export public {
  extern int LIMIT;
  int v_get(void);
}
int LIMIT = 77;
int v_get(void) { return LIMIT; }
```
`e1.c` (`-I` the directory of the modules):
```c
#pragma yasc
#include <stdio.h>
import me: LIMIT;
import ma as other;
__attribute__((noinline)) int rd(int k) { return LIMIT + k; }
int main(void) { printf("%d\n", rd(0)); return 0; }
```
`e2.c`: the same with `import ma as other; import me *;`. `t5.c`: `import ma: a_get; import mv: LIMIT;` and
`return LIMIT;` (the list of `ma` does not even name `LIMIT`).

| program | expected (the only plainly imported LIMIT) | tcc -O0 |
|---|---|---|
| e1.c | 77 (or an ambiguity error) | 10 |
| e2.c | 77 (or an ambiguity error) | 10 |
| t5.c | 77 (or an ambiguity error) | 10 |

Judge verdict `o0` for all three. The higher levels were not compared: the value is put in by the preprocessor.

## Root cause
Pass: none (front end). `source/frontend/gen/decl/module.c`, `yasc_import_decl` 553-559 registers the plain names
through `yasc_star_add` (3329) and `yasc_only_add` (3350), which fill `yasc_star_map` from exports in `m->own`; a
module's constants are kept apart in `YascLoaded.cx` and are defined as macros under their plain name when the module
is loaded (docs/yasc_modules.md, "A constexpr by its module's name"). Neither side compares the two, so the macro
expands before the symbol lookup that would have found `me`'s listed `LIMIT` (inference from the code and the output;
not traced in a debugger).

Missing condition: a plain name brought by `:` or `*` is not also the constant macro of a different loaded module.

## Regression lock
none

## Likely fix
In `yasc_star_add` / `yasc_only_add`, and when a later module's constants are defined, compare the plain name with the
other loaded modules' `cx` lists: report "exported by more than one module" as for two `*` modules, or hide the macro
when only the other module's name was asked for plainly.

**Fix complexity:** M
