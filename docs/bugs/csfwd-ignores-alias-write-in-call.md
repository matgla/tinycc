# tcc_ir_opt_copy_source_load_fwd forwards a local copy's read to the source global over a call that writes the global through an `alias`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (reviewing the card of `tcc_ir_opt_copy_source_load_fwd`) · **Reported by:** MiniMax-M4

## Summary

For a call that is not pure, the pass keeps the forward only if the callee provably writes neither the source global's
field nor the local copy. It asks the callee's mod-ref summary about one `Sym *`. A callee that writes the same object
through a second symbol (`__attribute__((alias))`) is answered "does not write", the region stays clean, and the read is
redirected to the global.

## Reproducer

`out/z1_alias_call.c`:

```c
#include <stdio.h>
struct S { int i; int j; };
struct S G = {5, 6};
extern struct S H __attribute__((alias("G")));
static __attribute__((noinline)) void setit(void) { H.i = 42; }
__attribute__((noinline)) int f(void) {
  struct S x;
  int u;
  x = G;
  setit();
  u = G.i;
  if (x.i != u) return 1;
  return 0;
}
int main(void) { printf("%d\n", f()); return 0; }
```

clang (with ASan and UBSan), clang -O2, gcc -O2 and tcc -O0 print `1`.
tcc -O1, -O2 and -Os print `0`.

With `TCC_DISABLE_PASS=copy_source_load_fwd` the program prints `1` at every level.

## Root cause

`source/opt/flat/memory/copy_source_load_fwd.c`, `tcc_ir_opt_copy_source_load_fwd` line 974: the `MemLoc` handed to
`tcc_ir_call_may_write` names `fields[fi].sym` only. The callee writes `H`, a second `Sym *` of the same object, so the
summary answers that `G.i` is not written.

Missing condition: a callee that writes a symbol which is an alias of, or has an alias of, the copy's source global must
count as writing that global's bytes.

## Regression lock

None.

## Likely fix

The same canonical-symbol resolution as for a direct store (see `csfwd-ignores-alias-symbol.md`): the mod-ref query has
to be asked for every symbol of the object, or a callee that writes any symbol of the object has to be treated as writing
it. Not verified; the summary itself lives outside this file.

**Fix complexity:** M
