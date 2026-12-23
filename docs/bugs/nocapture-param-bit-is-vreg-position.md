# param_nocapture numbers its bits by PARAM vreg, the caller reads them by argument index

**Status:** closed (fixed 2026-12-23: `tcc_ir_analyze_param_nocapture` excludes variadic functions and parameters from the first `struct`/`_Complex` onwards so `PARAM` vreg positions match caller argument indices) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `nrvo_uses`) · **Reported by:** claude-sonnet-5-5

## Summary

A struct passed by value takes several PARAM vreg positions. `nrvo_uses` records the escape of parameter vreg `Pn` as bit `n`,
but its reader tests bit `pidx`, the index of the argument at the call. A pointer after such a struct is stored to a global and
still reported "not captured". `sret_nrvo` then merges two locals whose bytes the global still tells apart.

## Reproducer

```c
#include <stdio.h>
struct B { long long x; int y[3]; };
struct R { int a[64]; };
int *g; int sink;
__attribute__((noinline)) static void keep(struct B b, int *p) { g = p; sink = b.y[0]; }
__attribute__((noinline)) struct R f(int k) {
  struct B b = {1, {2, 3, 4}};
  struct R t, u;
  for (int i = 0; i < 64; i++) t.a[i] = k + i;
  keep(b, &t.a[0]);
  u = t;
  u.a[0] = 70;
  u.a[1] = *g;
  return u;
}
int main(void) { struct R r = f(5); printf("%d %d\n", r.a[0], r.a[1]); return 0; }
```

`70 5` in clang (ASan, UBSan silent) and at -O0; `70 70` at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=param_nocapture`.
Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## Root cause

IR of `keep` after `param_nocapture`:

```
0001: T2 <-- P4 [LOAD]                      P4 is `p`, argument 1
0002: GlobalSym***DEREF*** <-- T2 [STORE]
```

`TCC_NOCAPTURE_DBG=1`: `keep at=3 escapes=10` (bit 4) and `at=5 escapes=4`; bit 1 stays clear.
`TCC_NRVO_DBG=1`: `f: built in *P0, 2 objects`.

`source/opt/flat/memory/sret_nrvo.c`, `nrvo_uses`: line 856 sets `1ull << TCCIR_DECODE_VREG_POSITION(v)`, line 909 tests
`nocapture & (1u << pidx)`. `tcc_ir_analyze_param_nocapture` also takes `ir->next_parameter` as the number of bits.

Missing condition: **a parameter's vreg position is its argument index**.

## Regression lock

None.

## Likely fix

Translate between the two numberings when the mask is recorded, or record no mask for a function in which they differ.

Which parameters in front of the pointer shift it (`keep(X d, int *p) { g = p; }`, all `70 70` for `70 5` at -O1, -O2 and -Os, clang with
the sanitizers silent): a struct of 5, 8 or 12 bytes, `_Complex float`, `_Complex double`. Also a variadic one, `keep(struct B b, ...)` with
`g = va_arg(ap, int *)`: the mask has a bit for every PARAM vreg, so it covers an argument that has no PARAM at all. A fix that only
translates the numbers must leave variadic arguments out. Not shifted: `long long`, `double`, a struct of 36 bytes.
A callee that also stores the struct's members can come out right by accident, because those set the bit that is tested.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: nrvo_uses in sret_nrvo.c records escapes per PARAM vreg position while its reader tests the argument index and tcc_ir_analyze_param_nocapture counts arguments; the two numberings must be mapped (and variadics excluded) across the two passes.)
