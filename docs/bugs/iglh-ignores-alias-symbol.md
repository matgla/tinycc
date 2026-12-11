# invariant_global_load_hoist reuses a global's value over a store through another name of it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_invariant_global_load_hoist`) · **Reported by:** claude-sonnet-5-5

## Summary

Two symbols that name one object (`__attribute__((alias))`, or an `__asm__` label) are taken for two objects.

## Reproducer

```c
#include <stdio.h>
int g = 7;
extern int h __attribute__((alias("g")));
__attribute__((noinline)) int f(int k) { int a = g; h = k; int b = g; return a*100+b; }
int main(void) { printf("%d\n", f(4)); return 0; }
```

clang with sanitizers and tcc -O0 print `704`; tcc -O1, -O2 and -Os print `707`.
`TCC_IR_EXEC=200`: `f: after ZZ_iglh: input 0: returns 0x586, was 0x80000578`.

The same with `extern int h __asm__("g");` instead of the alias line: `704` at -O0, `707` at -O1, -O2 and -Os.

```
0000: V0 <-- GlobalSym(g)***DEREF*** [LOAD]
0002: GlobalSym(h)***DEREF*** <-- T0 [STORE]
0003: V1 <-- V0 [ASSIGN]                  was: V1 <-- GlobalSym(g)***DEREF*** [LOAD]
```

## Root cause

`source/opt/flat/memory/invariant_global_load_hoist.c`, `tcc_ir_opt_invariant_global_load_hoist`: a direct global STORE
only excludes its own `Sym *` (`written_globals[k] == ref->sym`).

Missing condition: a store to a symbol that is, or may be, another name of the loaded object stops the reuse.

The sibling has the same gap: [global-sl-fwd-ignores-alias-symbol.md](global-sl-fwd-ignores-alias-symbol.md). Here the
IR shows `ZZ_gslfwd` leaving the load alone and `ZZ_iglh` replacing it.

## Regression lock

None.

## Likely fix

One shared "may be the same object" test for both passes, comparing the resolved ELF section and value, not `Sym *`.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_invariant_global_load_hoist in opt/flat/memory/invariant_global_load_hoist.c needs the same shared alias-aware symbol identity test (written_globals[k] == ref->sym at lines 106/234) as sl_forward.c; not local to one function.)
