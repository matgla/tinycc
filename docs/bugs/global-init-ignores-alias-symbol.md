# global_init folds a static to its initialiser although an `alias` of it is written

**Status:** open · **Severity:** correctness (miscompile, plain GNU C) · **Found:** 2026-12-03 (review of `tcc_ir_opt_global_init_prop`) · **Reported by:** claude-sonnet-5-5

## Summary
`extern int ax __attribute__((alias("x")));` names the object of `static int x`. A store to `ax` marks the alias `Sym`
(`possibly_written`, `addrtaken`), not `x`, so `tcc_ir_opt_global_init_prop` folds every read of `x` to its initialiser.

## Reproducer
`out/c1.c` (also `out/d1.c`, where the address of the alias is taken and the write goes through it):
```c
#include <stdio.h>
static int x = 3;
extern int ax __attribute__((alias("x")));
__attribute__((noinline)) void w(int v){ ax = v; }
__attribute__((noinline)) int r(void){ return x; }
int main(void){ int a=r(); w(8); printf("%d %d\n",a,r()); return 0; }
```
clang (ASan/UBSan, -O2), gcc -O2 and tcc -O0 print `3 8`; tcc -O1, -O2, -Os print `3 3`. With `TCC_DISABLE_PASS=global_init`
-O2 is correct. Judge verdict: hit. Same family as the other `*-ignores-alias-symbol` reports (global_sl_fwd, iglh, load_cse...),
but global_init is not listed in any of them.

## Root cause
`source/opt/flat/scalar/global_init_prop.c`, `tcc_ir_opt_global_init_prop`, lines 74 and 87: `sym->a.possibly_written` and
`sym->a.addrtaken` are read from the symbol named by the operand only. The writes were recorded on the alias symbol.

Missing condition: the flags of every symbol that names the same object (alias targets) have to be taken into account.

## Second way: a read through the alias folds to the alias's own (empty) initialiser

Programs from the group review of `source/frontend/gen/core/unused.c` by the local Flash-Next -> Qwen4-35B setup (next35,
2026-12-06); judged and attributed by claude-opus-5-5. Nothing is written: the alias is `static` and read.

```c
#include <stdio.h>
static int target_value = 41;
static int alias_value __attribute__((alias("target_value")));
__attribute__((noinline)) int read_alias(int add) { return alias_value + add; }
int main(void) { printf("%d\n", read_alias(1)); return 0; }
```

Hosts and tcc -O0: `42`. tcc -O1, -O2, -Os: `1`. The object file is the same at -O0 and -O1 (`alias_value` and
`target_value` at one address of `.data`, holding 41); the difference is in `read_alias`: after `global_init`,
`GlobalSym(alias_value)***DEREF*** ADD P0` becomes `#0 ADD P0`. The alias `Sym` has no initialiser of its own and is never
written, so the pass folds it to zero. An alias of an alias (`static int top __attribute__((alias("mid")))`) does the same.

Missing condition here: **a symbol that is an alias has no value of its own**; fold only through the target's initialiser
and the target's (and every alias's) write marks, or not at all.

## Likely fix
Do not fold a non-const static that is the target of any alias (record `a.aliased` on the target when the alias attribute is
resolved), or propagate the marks from the alias `Sym` to its target.

**Fix complexity:** S
