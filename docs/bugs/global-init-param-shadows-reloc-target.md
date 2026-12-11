# global_init folds a const pointer to `&target` by name; a parameter of the same name is found instead

**Status:** open · **Severity:** correctness (link error "undefined symbol", plain C) · **Found:** 2026-12-03 (review of `tcc_ir_opt_global_init_prop`) · **Reported by:** claude-sonnet-5-5

## Summary
The fold of a load of a const pointer global to `&Target+addend` finds the target through `sym_find(tok_alloc_const(name))`.
That looks the name up in the scope that is open while the function is optimised, where a parameter (function scope
is still open) can hide the file-scope symbol. The IR then names the parameter's `Sym`, which has no ELF symbol.

## Reproducer
`out/b4.c` (`out/a3.c` is the same with a warning):
```c
#include <stdio.h>
static int g = 7;
static int *const p = &g;
__attribute__((noinline)) int f(int g, int k){ return *p + g + k; }
int main(void){ printf("%d\n", f(100, 1)); return 0; }
```
Hosts and tcc -O0 print `108`; tcc -O1, -O2, -Os fail at link: `tcc: error: undefined symbol 'g'`. With
`TCC_DISABLE_PASS=global_init` -O2 builds and runs. Judge verdict: hit (compile error at every optimised level). Block-scope
locals (b5.c) and local statics (b1.c) were not found shadowing (their scope is already closed), only parameters.

## Root cause
`source/opt/flat/scalar/global_init_prop.c`, `tcc_ir_opt_global_init_prop`, line 179-180: `tok_alloc_const(tname)` then
`sym_find(tok)` resolves by name in the current scope instead of by the relocation's symbol index.

Missing condition: the `Sym` found must be the one the relocation names (the global symbol), not a local that has the same
token.

## Likely fix
Use `sym_find2`-style lookup in the global stack (`global_stack`) or keep a map ELF symbol index -> Sym; at least check that
the found `Sym` has `elfsym(tsym)` equal to `tgt_esym`.

**Fix complexity:** S
