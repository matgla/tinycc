# global_init folds a static to its initialiser although a block-scope `extern` of it is written

**Status:** open · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-03 (verifying the card of `tcc_ir_opt_invariant_global_load_hoist`) · **Reported by:** claude-opus-5-5

## Summary

`extern int g;` in a block, after `static int g = 7;`, names the same object (C11 6.2.2p4). A write or an address taken
through that declaration is not seen by `tcc_ir_opt_global_init_prop`, and every read of `g` becomes 7.

## Reproducer

```c
#include <stdio.h>
static int g = 7;
__attribute__((noinline)) void set(int k) { extern int g; g = k; }
__attribute__((noinline)) int get(void) { return g; }
int main(void) { set(4); printf("%d\n", get()); return 0; }
```

clang with sanitizers and tcc -O0 print `4`; tcc -O1, -O2 and -Os print `7`. With `TCC_DISABLE_PASS=global_init`, -O2
prints `4`. Without the inner `extern int g;` every level prints `4`.

The same for the address: `void put(int *p, int k) { *p = k; }` and `void set(int k) { extern int g; put(&g, k); }`
print `4` at -O0 and `7` at -O1, -O2 and -Os.

In one function, `int a = g; { extern int g; g = k; } int b = g;` gives `TCC_IR_EXEC=200`:
`f: after global_init: input 0: returns 0x2c3, was 0x800002bc`.

## Root cause

`source/opt/flat/scalar/global_init_prop.c`, `tcc_ir_opt_global_init_prop`, lines 74 and 87, trusts
`sym->a.possibly_written` and `sym->a.addrtaken` of the symbol in the IR. That is the file-scope `Sym`, because
`canonical_global_sym` (`source/frontend/gen/sym/attr_merge.c`) replaces the block-scope one. The frontend sets the marks
on `vtop->sym`, the block-scope copy, which is freed at the end of the block: `possibly_written` in
`source/frontend/gen/store/vstore.c:310`, `316`, `source/frontend/gen/expr/indir.c:186`,
`source/frontend/gen/expr/unary.c:1185`, `source/frontend/gen/op/bcheck.c:94`; `addrtaken` in
`source/frontend/gen/expr/unary.c:165`. Read in the source; the flags themselves were not printed.

Missing condition: a mark on a block-scope declaration has to reach the file-scope symbol of the same object.

Not checked: the other readers of the two marks (`indir.c:109`, `const_eval.c:128`, `objsize.c`), and the other places that set
`addrtaken`.

## Regression lock

None.

## Likely fix

Set both marks through one helper that also marks `canonical_global_sym(sym)`, and use it at all the places above.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: possibly_written and addrtaken are set on the block-scope Sym at six frontend sites (vstore.c, indir.c, unary.c, bcheck.c) while global_init_prop.c reads the file-scope Sym; needs one shared helper used at every site.)
