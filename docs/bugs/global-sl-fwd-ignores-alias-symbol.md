# global_sl_fwd forwards a store over a write through an `alias` of the same variable

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verifying the card of `tcc_ir_opt_global_sl_fwd__timed`) · **Reported by:** claude-opus-5-5

## Summary

Two symbols made one object by `__attribute__((alias))` are taken for two objects.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g = 3; extern int a __attribute__((alias("g")));
NI int f(int x){ g = 1; a = x; return g + 1; }
int main(void){ int r=f(5); printf("%d\n", r); return 0; }
```

gcc and clang (-O0 and -O2) and tcc -O0 print `6`; tcc -O1, -O2 and -Os print `2`. With `TCC_DISABLE_PASS=global_sl_fwd` -O2 prints `6`.
`TCC_IR_EXEC=200`: `f: after global_sl_fwd: input 0: returns 0x2`.

```
0000: GlobalSym(g)***DEREF*** <-- #1 [STORE]
0002: GlobalSym(a)***DEREF*** <-- T0 [STORE]
0003: T1 <-- #1 ADD #1                        was: GlobalSym(g)***DEREF*** ADD #1
```

## Root cause

`source/opt/flat/memory/sl_forward.c`, `tcc_ir_opt_global_sl_fwd__timed`: a STORE to a GlobalSym kills only entries with the same `Sym *`
(the overlap loop and the refresh after it). `canonical_global_sym` (`source/frontend/gen/sym/attr_merge.c`) unifies block-scope
`extern` copies of one name, not two names.

Missing condition: a store to a symbol that is an alias, or has one, kills the entries of every symbol of that object.

## Regression lock

None.

## Likely fix

A flag on both symbols when `apply_alias_attribute` runs; the pass then clears the table at such a store. Not verified. An alias may be
declared after the function that is being compiled. Other passes that compare `Sym *` were not tried.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_global_sl_fwd__timed in opt/flat/memory/sl_forward.c needs a shared "may be the same object" symbol test that understands alias/asm-label names, set in apply_alias_attribute (frontend/gen/sym/attr_merge.c) and used by several passes.)
