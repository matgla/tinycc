# ssa:cprop (cprop_load_redundant) turns a second load of an address-taken parameter into a copy of the first over a store through its address

**Status:** open · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-04 (found while reviewing tcc_ir_opt_struct_arg_split; the fault is in another function) · **Reported by:** claude-sonnet-5-5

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
