# ssa:cprop (cprop_load_redundant) turns a second load of an address-taken parameter into a copy of the first over a store through its address

**Status:** partially done · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-04 (found while reviewing tcc_ir_opt_struct_arg_split; the fault is in another function) · **Reported by:** claude-sonnet-5-5

## Summary
`T4 <-- P0 [LOAD]` (a read of the home of the address-taken parameter `x`) after `T0 <-- P0 [LOAD]` becomes `T4 <-- T0` although
a `*q = 99` with `q == &x` lies between them. Wrong code at -O1, -O2, -Os. The same shape with a local `unsigned x` instead of
the parameter is right (`out/e2v.c`). Close to load-cse-keeps-load-through-address-taken-param.md (same missing condition) but another
pass and function; `TCC_DISABLE_PASS=ssa:cprop,ssa:guard_collapse` repairs this program (guard_collapse calls the cprop code), and
`TCC_DISABLE_PASS=ssa:ptr_store_dse,ssa:dce` does not (so the known ptr-store-dse-ignores-store-through-root-address.md is not the
cause of this program).

## Reproducer
Program, judged "hit" (clang ASan/UBSan, clang -O2, gcc -O2 and tcc -O0 agree): `out/e2.c` (it carries the hard-float pragma of the
other programs; not tried without it). The struct initialisers make the front end emit the `LOAD`s of `P0`: the same shape with
plain `int a = x; *q = 99; int b = x;` was not wrong in the one program tried.

```c
struct w3 { unsigned a, b, c; };
__attribute__((noinline)) unsigned u3(unsigned k, struct w3 s, unsigned m) { return k * 7u + s.a * 100000u + s.b * 1000u + s.c * 10u + m; }
__attribute__((noinline)) unsigned e2(unsigned x, unsigned y, unsigned z)
{
  unsigned *q = &x;
  struct w3 s = {x, y, z};
  *q = 99;
  struct w3 t = {x, y, z};
  *q = 5;
  return u3(x, s, 1) * 3u + u3(x, t, 2);
}
/* main: printf("%u\n", e2(1, 2, 3)); */
```

| level | output |
|---|---|
| host, tcc -O0 | `10208265` |
| tcc -O1, -O2, -Os | `408265` (`t.a` is 1, not 99) |

`TCC_IR_EXEC=200`: `after ssa:cprop: ... call u3: argument 1 is 0x80000000, was 0x63`.

IR before / after `ssa:cprop`:
```
0004: T0 <-- P0 [LOAD]                       0004: T0 <-- P0 [LOAD]
0011: T3***DEREF*** <-- #99 [STORE]          0011: T12***DEREF*** <-- #99 [STORE]     (writes P0, T12 == &P0)
0015: T4 <-- P0 [LOAD]                       0015: T4 <-- T0 [ASSIGN]
```

A shorter program, plain C, from the group review of `backend/generators/function.c` (GLM-5.4, 2026-12-05): `short` and
`unsigned short` parameters written through their own address. Hosts and tcc -O0 `2050001`, tcc -O1/-O2/-Os `1050000`
(judge: `irexec` names `ssa:cprop`; with `TCC_DISABLE_PASS=ssa:cprop,ssa:guard_collapse` both reloads come back).

```c
static int __attribute__((noinline)) f(short s, unsigned short us)
{
  short *ps = &s; unsigned short *pus = &us;
  *ps = (short)(s * 2); *pus = (unsigned short)(us + 1);
  return (int)s * 1000 + (int)us;
}
/* main: printf("%d\n", f(1000, 50000)); */
```

## Root cause
source/opt/ssa/scalar/cprop.c, `cprop_load_redundant` (OPT_GEN_SSA at line 220), the backward scan at lines 263-286: a STORE is a barrier
only `&& src.is_lval` (line 266), and a def of an address-taken VAR/PARAM only counts when `src.is_lval` (lines 270-286). The source here
is the plain vreg `P0` (not an lval), whose storage an address-taken parameter shares with `*q`.

Missing condition: when the source vreg is an address-taken VAR/PARAM (`tcc_ir_vreg_live_interval(ir, v)->addrtaken`), any STORE /
STORE_INDEXED / STORE_POSTINC between the two loads ends the scan.

## Regression lock
None.

## Likely fix
In the scan, before the `src.is_lval` test: look up the live interval of `src_vr` once, and when `addrtaken` is set (or the interval is
unknown) return 0 at the first store through a pointer.

**Fix complexity:** S

## Fix (partially done)

- Problem: `cprop_load_redundant` treated a STORE as a barrier only for `is_lval` sources, so a second load of an address-taken VAR/PARAM home was folded to the first load over a `*q` store through its address.
- Change: in the backward scan, when the source is a VAR/PARAM whose live interval is `addrtaken` (or unknown), bail on a store through a pointer: `STORE_INDEXED`/`STORE_POSTINC` always, and a deref `STORE` unless the pointer provably resolves (`ssa_opt_resolve_lea_stackloc_ex`) to a different VAR/PARAM home.
- Test: tests/ir_tests/1141_cprop_load_redundant_param_addr.c (fails on the unfixed compiler at -O1, -O2, -Os; passes at all four levels after the fix). The report's exact two-store `e2` is tests/ir_tests/1142_cprop_load_redundant_two_store.c, registered as strict xfail at -O1/-O2/-Os.
- Code size: finish.py totals -O1 7420758 -> 7420756 (-2), -O2 6321930 -> 6321934 (+4), -Os 6151874 -> 6151878 (+4). The only function that grew is `AdjustSize` in tests/benchmarks/mibench/consumer/typeset/lout-3.24/z16.c (+4 at all three levels, one instruction of downstream register-allocation churn from a fold now conservatively blocked over an address-taken parameter with an intervening pointer store that cannot be proven non-aliasing); it is not a runnable test.
- Remaining: the report's two-store `e2` still prints `408265` at -O1/-O2/-Os, because the `#99` store is independently dropped by `ssa:dce` (`dce-overwrite-stores-misses-read-of-addrtaken-param.md`) and by `ssa:ptr_store_dse` (`ptr-store-dse-misses-read-of-addrtaken-param.md`); disabling both of those passes on the fixed compiler gives `10208265`. Those two reports are already filed and are not fixed here; 1142 stays xfail until both are.
