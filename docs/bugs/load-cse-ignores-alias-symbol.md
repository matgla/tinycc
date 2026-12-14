# ssa:load_cse keeps a global's value over a store through another symbol of the same object

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verifying the card of `lcse_join_filter_globals`) · **Reported by:** claude-opus-5-5

## Summary

The global facts of load_cse are keyed by `Sym *`. A store to a symbol drops only the facts of that `Sym *`, so a second symbol of the
object keeps the old value. It happens at a join (`lcse_join_filter_globals`) and in a straight line (`gload_process_block`).

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g = 3; extern int a __attribute__((alias("g")));
NI int f(int c, int x) { int r = g; if (c) a = x; return r * 100 + g; }
int main(void) { printf("%d\n", f(1, 5)); return 0; }
```

clang -O0 with ASan and UBSan, gcc -O2 and tcc -O0 print `305`; tcc -O1, -O2 and -Os print `303`. With
`TCC_DISABLE_PASS=ssa:load_cse_join` -O2 prints `305`.
`TCC_IR_EXEC=200`: `f: after ssa:load_cse: input 0: returns 0x586, was 0x8d4aee7e`.

```
0000: T4 <-- GlobalSym(g)***DEREF*** [LOAD]
0002: JMP to 5  if "=="
0004: GlobalSym(a)***DEREF*** <-- P1 [STORE]
0006: T3 <-- T4 [ASSIGN]                  was: T3 <-- GlobalSym(g)***DEREF*** [LOAD]
```

Also wrong at -O1, -O2 and -Os:

- the stored value kept: `g = y; if (c) a = x; return g;`;
- an indexed store, `int g[4]`, `a` its alias: `r = g[1]; if (c) a[i] = x; return r * 100 + g[1];`;
- no join: `int r = g; a = x; return r * 100 + g;`, and the same with `a[i] = x`. `TCC_IR_EXEC` names `ssa:load_cse` for both;
  `TCC_DISABLE_PASS=ssa:load_cse_join` does not help there.

### Plain C: two block-scope `extern`

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int x, ...)
{
  extern int g;
  int r = g;
  if (c) { extern int g; g = x; }
  return r * 100 + g;
}
int g = 3;
int main(void) { printf("%d\n", f(1, 5)); return 0; }
```

`305` with clang, gcc -O2 and tcc -O0; `303` at -O1, -O2 and -Os; `305` at -O2 with `TCC_DISABLE_PASS=ssa:load_cse_join`. The cause is
the one of [dead-global-stores-split-undefined-extern.md](dead-global-stores-split-undefined-extern.md): one name, two `Sym *`, while `g` has
no ELF symbol. A fix in `canonical_global_sym` should close this part, not the part with `alias`.

## Root cause

`source/opt/ssa/memory/load_cse.c`:

- `lcse_join_filter_globals`, lines 1450-1471: the direct and the indexed store drop the entries with `entries[k].sym == sym`;
- `gload_process_block`, lines 1919-1927, 1964-2023 and 2024-2032: the same test.

Missing condition: a store to a symbol drops the facts of every symbol that names the same object.

`TCC_DISABLE_PASS=ssa:load_cse` does not switch everything off: `guard_collapse.c:34` calls `ssa_opt_load_cse` itself.

## Regression lock

None.

## Likely fix

Not verified. One shared "may be the same object" test, as proposed for the siblings
([global-sl-fwd](global-sl-fwd-ignores-alias-symbol.md), [iglh](iglh-ignores-alias-symbol.md),
[licm](licm-global-load-ignores-alias-symbol.md), [global_store_dse](global-store-dse-ignores-alias-symbol.md)).

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: lcse_join_filter_globals and gload_process_block in opt/ssa/memory/load_cse.c need the shared alias-aware "same object" symbol test used by several passes, plus the canonical_global_sym change in frontend/gen/sym/attr_merge.c for the extern part.)
