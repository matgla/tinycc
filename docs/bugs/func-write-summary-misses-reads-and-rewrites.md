# The write summary of a function claims bytes that it reads first or never writes

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second look at the open reports with the IR interpreter) · **Reported by:** claude-opus-5-5

## Summary

`tcc_ir_compute_func_write_summary` says which bytes behind each pointer parameter a function writes before anything can read
them. `dead_init_via_call` deletes the caller's stores to those bytes. The summary misses two kinds of reads, ignores that a parameter
may be rewritten, and counts parameters by vreg. The caller's initialisation is lost. Plain C, wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
int *g;
__attribute__((noinline)) int swap_in(int *p) { int old = *g; p[0] = 1; return old; }           /* reads p[0] through g */
__attribute__((noinline)) int nth(int *p, int n) { int old = p[n]; p[0] = 1; return old; }       /* ... by an index */
__attribute__((noinline)) void second(int *p) { p++; *p = 1; }                                   /* writes p[1], not p[0] */
__attribute__((noinline)) void other(int *p, int *q) { p = q; p[0] = 1; }                        /* writes q[0] */
struct B { int y[2]; };
__attribute__((noinline)) void shifted(struct B b, int *p, int *q) { p[0] = b.y[0]; }            /* writes p[0], not q[0] */
int main(void)
{
  int a[2] = {5, 6};
  g = a;
  printf("%d ", swap_in(a));
  int b[2] = {5, 6};
  printf("%d ", nth(b, 0));
  int c[2] = {5, 6};
  second(c);
  printf("%d ", c[0]);
  int d[2] = {5, 6}, e[2] = {7, 8};
  other(d, e);
  printf("%d ", d[0]);
  int h[2] = {5, 6}, i[2] = {7, 8};
  shifted((struct B){{3, 4}}, h, i);
  printf("%d\n", i[0]);
  return 0;
}
```

`5 5 5 5 7` at -O0 and in clang with `-fsanitize=address,undefined` (silent); `0 1 0 268457152 -1` at -O1, -O2 and -Os (stack
garbage). Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right at all three levels when `tcc_ir_opt_dead_init_via_call`
returns at once (patched build; the pass has no `TCC_DISABLE_PASS` name).

The IR interpreter is silent: it takes the same summary for what the callee does (`irexec.c: xv_call`, "what the callee writes before it looks").

## Root cause

`source/opt/flat/ipa/func_write_summary.c`, `tcc_ir_compute_func_write_summary`:

1. `swap_in`: the read scan skips an lvalue operand whose base is not a tracked parameter (`vp[sbit] < 0: continue`). A pointer loaded from
   a global, or from memory, may point to the same bytes.
2. `nth`: the scan looks at lvalue operands only. `LOAD_INDEXED` names its base as a value, so `p[n]` is no read at all. With a second
   parameter (`int e(int *p, int *r, int n) { int t = r[n]; p[0] = 1; return t; }`, called as `e(x, x, 0)`) it does not set `read_params` either.
   `char` and `int` elements alike.
3. `second`, `other`: the map from vregs to (parameter, offset) is one for the whole function. It is seeded with `Pn = (n, 0)` and an entry is never
   taken back, so after `p++` or `p = q` the store through `p` still counts as the byte at offset 0 of the old `p`.
4. `shifted`: bit and `param_idx` are the PARAM vreg position, `dead_init_via_call` looks up the argument with that index. A struct
   of two words or a `_Complex float` in front shifts them. The same confusion as in `nocapture-param-bit-is-vreg-position.md`. Not seen with `long long` or `double`.

Missing conditions: **nothing before the store reads memory through an address that is not a tracked parameter with a known offset;
the base vreg has one definition; a parameter's vreg position is its argument index**.

Tried and right: `*r` of another parameter (`read_params`), a read in front of a branch, a call before the store, `p[0] = r[0] + 1`.

## Regression lock

None for these shapes; `tests/unit/arm/armv8m/test_opt_dead_init_call.c` covers the pass.

## Likely fix

Not built. Stop the scan at the first memory read that is not an lvalue of a tracked parameter (a load through any other vreg, `LOAD_INDEXED`, block
copies, a symbol or static-chain read is harmless only when its object cannot be the caller's). Refuse a vreg with a second
definition, `PARAM` included. Record the argument index, not the vreg position, or make no summary when the two differ.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_compute_func_write_summary in opt/flat/ipa/func_write_summary.c needs several new conditions (stop at untracked reads incl. LOAD_INDEXED, single-definition base, argument index instead of PARAM vreg position), shared with dead_init_via_call.)
