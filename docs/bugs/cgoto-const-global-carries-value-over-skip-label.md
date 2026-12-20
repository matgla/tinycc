# A constant folded from a never-written static is carried over a `goto *` skip label

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-20 (variant of the `cgoto-fallthrough-value-computed-after-label` reproducer, while fixing it) · **Reported by:** Muse Glimmer 1.5 30B UD-Q4_K_XL (dflash)

## Summary
`a = 0; if (x) goto *&&skip; a = gg + 1; skip: return a + (gg & 0xff);` with `gg` a
static never written. At -O1, -O2 and -Os the function folds to a constant
return of `gg + 1 + 52` on both paths, so `f(1)` returns `4713` instead of `52`.
The parameter version of the same shape is fixed by the `ra:bump_sink` guard in
`cgoto-fallthrough-value-computed-after-label.md`; this constant-global version
still fails on the fixed compiler.

## Reproducer
```c
#include <stdio.h>
static int gg = 0x1234;
__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = gg + 1;
skip:
    return a + (gg & 0xff);
}
int main(void) { printf("%d %d\n", f(0), f(1)); return 0; }
```
gcc, clang, tcc -O0: `4713 52`. tcc -O1, -O2, -Os: `4713 4713`.

## Root cause
`global_init` folds `gg` to `#4660`, so `ssa:fold` makes the fall-through
definition `V0 <-- #4661` at the `first` block. `ssa:const_prop_tmp` then folds
the read of `V0` after `skip` to that constant (`T1 <-- #4713`) although the
`skip` block (B3, preds B1 via `IJUMP` and B2 via fall-through) is also entered
by `goto *targets[1]`, where `V0` is still `#0`. No phi is inserted for `V0` at
the join in `ssa_phi`. The carry of a VAR constant over an address-taken label
is the same family as
[const-prop-tmp-ignores-computed-goto-label](const-prop-tmp-ignores-computed-goto-label.md)
(a loop back-edge there; a forward `goto *` skip here) and
[known-bits-ignores-computed-goto-label](known-bits-ignores-computed-goto-label.md).

## Regression lock
`tests/ir_tests/1072_cgoto_const_global_skip.c` (xfail, this report).

## Likely fix
Make `ssa:const_prop_tmp` (and the flat `const_prop_tmp` if it carries the same
fact) drop VAR tracking at an address-taken label / IJUMP entry, or insert the
missing phi for `V0` at the join so the fold cannot cross it.

**Fix complexity:** M
