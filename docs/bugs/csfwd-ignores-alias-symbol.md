# tcc_ir_opt_copy_source_load_fwd forwards a local copy's read to the source global over a store through an `alias` of that global

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (reviewing the card of `tcc_ir_opt_copy_source_load_fwd`) · **Reported by:** MiniMax-M4

## Summary

A local frame slot holds a copy of a global's bytes; the pass redirects a later read of that slot to the global itself.
A store to the same object through a second symbol (`__attribute__((alias))`) is taken for a store to a different object,
so the region between the copy and the read is called clean and the read is redirected.

## Reproducer

`out/e_alias.c`:

```c
#include <stdio.h>
struct S { int i; int j; };
struct S G = {5, 6};
extern struct S H __attribute__((alias("G")));
__attribute__((noinline)) int f(void) {
  struct S x;
  int t;
  x = G;
  H.i = 42;
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}
int main(void) { printf("%d\n", f()); return 0; }
```

clang (with ASan and UBSan), clang -O2, gcc -O2 and tcc -O0 print `1`.
tcc -O1, -O2 and -Os print `0`.

With `TCC_DISABLE_PASS=copy_source_load_fwd` the read is left alone (`CMP StackLoc[-12],V0`) and the program prints `1`.

```
0002: StackLoc[-12] <-- T0 [STORE]            the copy of G.i
0004: GlobalSym(H)***DEREF*** <-- #42 [STORE] the write through the alias
0006: CMP StackLoc[-12],V0                    was: CMP GlobalSym(G)***DEREF***,V0
```

## Root cause

`source/opt/flat/memory/copy_source_load_fwd.c`, `csf_store_effect` (line 406), reached from
`tcc_ir_opt_copy_source_load_fwd` line 947: `if (dref->sym != gsym) return 0;` takes two `Sym *` of one object for
two objects. `canonical_global_sym` (`source/frontend/gen/sym/attr_merge.c`) unifies block-scope `extern` copies of one
name, not two names.

Missing condition: a store to a symbol that is an alias of, or has an alias of, the copy's source global must count as a
write to that global's bytes.

## Regression lock

None.

## Likely fix

Resolve both symbols to the object's canonical symbol before comparing, or set a flag on both when
`apply_alias_attribute` runs and treat a flagged store as a write to every symbol of the object. Not verified. An alias
may be declared after the function being compiled. The same `Sym *` comparison is used for the profitability gate
(`csf_global_field_read_exists`, line 555) and, through the mod-ref query, for calls (line 974).

**Fix complexity:** M
