# global_store_dse removes a store that is read through an `alias` or an `__asm__` label

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `ssa_opt_global_store_dse`) · **Reported by:** claude-sonnet-5-5

## Summary

Two symbols that name one object are taken for two objects: a read through one does not keep the pending store to the other.

## Reproducer

```c
#include <stdio.h>
#include <stdlib.h>
#define NI __attribute__((noinline))
static void chk(int a,int b){ if (a!=b) abort(); }
int g[2] = {3,3}; extern int a[2] __attribute__((alias("g")));
NI int f(int x){ g[1] = x; int t = a[1]; g[1] = 7; chk(g[1],7); g[1] = 8; chk(g[1],8); return t; }
int main(void){ int r=f(5); printf("%d\n", r); return 0; }
```

tcc -O0 prints `5`; -O1, -O2 and -Os print `3`. With `TCC_DISABLE_PASS=ssa:guard_collapse` -O2 prints `5`.
`TCC_IR_EXEC=200`: `f: after ssa:guard_collapse: input 0: returns 0x40, was 0x80000000 (at 18)`.
clang -O0, -O1, -O2, -Os print `5`, and clang -O0 with ASan and UBSan is silent. gcc 16.2.1 -O0 prints `5` but -O2
prints `3`; why gcc does so was not examined.

The same result with: a struct (`struct S { int v, o; } g`, alias `a`, `a.v`); the same struct with
`extern struct S a __asm__("g");`; a scalar `__attribute__((weak)) int g = 3;` with an alias.

Before the pass and after it:

```
0001: GlobalSym(g)+4***DEREF*** <-- P0 [STORE]      -> NOP
0002: T4 <-- GlobalSym(a)+4***DEREF*** [LOAD]
0003: GlobalSym(g)+4***DEREF*** <-- #7 [STORE]      -> NOP
0010: GlobalSym(g)+4***DEREF*** <-- #8 [STORE]
```

The shapes matter only to get the stores to the pass: `chk` leaves the fall-through JUMPs that make
`guard_collapse` run it, and a nonzero addend, a struct or a weak symbol keeps `global_base_share` from rewriting
the stores to STORE_INDEXED first.

## Root cause

`source/opt/ssa/memory/global_store_dse.c`: `gsd_read_reset` (line 30) drops pending stores only with
`pend[k].sym == ref->sym`.

Missing condition: a read of a symbol keeps the pending stores of every symbol that may name the same object.

## Regression lock

None.

## Likely fix

On a symbol read, drop every pending store whose symbol resolves to the same section and an overlapping address, or
that is not known to be distinct (undefined, alias, asm label). Simplest: a symbol read drops all pending stores
unless both are ordinary definitions. Not verified. Related: [global-sl-fwd-ignores-alias-symbol.md](global-sl-fwd-ignores-alias-symbol.md),
[iglh-ignores-alias-symbol.md](iglh-ignores-alias-symbol.md).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: gsd_read_reset in global_store_dse.c compares only sym tokens; it needs a same-object test (same section and address, or unknown) for pending stores.)
