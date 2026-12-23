# lexpand's first ASSIGN coalesces away the definition of a vreg another vstack entry still reads

**Status:** closed (fixed 2026-12-23: `lexpand` in `longlong.c` and signed 32->64 widening `gv_dup()` in `cast.c` set `prevent_coalescing` when another vstack entry still shares `vtop->vr`; all 3 reproducers pass: `0 30064771093`/`0 47244640289`, `0 40`/`0 100`, `0 2`/`0 8`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `source/frontend/gen/value/longlong.c:lexpand`) · **Reported by:** MiniMax-M4

## Summary

`lexpand` materialises the 64-bit value it is given with one ASSIGN, `full = vtop`
(`longlong.c:137`), and lets that ASSIGN coalesce. `tcc_ir_put`'s coalescing peephole
(`source/ir/gen/put.c:383-465`) then renames the *previous* instruction's destination to
`full.vr` and drops the ASSIGN, **without checking whether the source vreg has any other
reader**. When the value on the vstack is a TEMP that another vstack entry still names --
`__builtin_mul_overflow` keeps such copies (`overflow.c:585-587`: `vpushv(vtop)`,
`vpushv(vtop - 1)` for the overflow check) -- every other reader of the old vreg is left
with a vreg nothing defines. The register allocator gives that vreg a pair it never writes,
so those reads return whatever the caller left in the registers.

The multiplication itself is right (it reads `full`); the overflow flag, which reads the
copy, is wrong. Which registers the undefined vreg gets depends on the level, so the wrong
flag shows at `-O1`, `-O2` and `-Os` while `-O0` happens to read a harmless value in the
program below (and the same construct miscompiles at `-O0` too with other operand values --
see "Also").

## Reproducer

`~/.cache/tinycc-review/m4c/longlong__lexpand/out/x2.c`:

```c
#include <stdio.h>

__attribute__((noinline)) int f(unsigned long long p, unsigned long long q, unsigned long long b, unsigned long long *r)
{
  return __builtin_mul_overflow(p + q, b, r);
}

__attribute__((noinline)) unsigned long long seed(unsigned long long x)
{
  return x * 0x100000003ULL;
}

int main(void)
{
  unsigned long long r = 0;
  unsigned long long s1 = seed(0x123456789ULL);
  unsigned long long s2 = seed(0x987654321ULL);
  int o;
  o = f(3ULL, 4ULL, 0x100000003ULL, &r);
  printf("%d %llu\n", o, r);
  o = f(5ULL, 6ULL, 0x100000003ULL, &r);
  printf("%d %llu\n", o, r);
  printf("%llu %llu\n", s1, s2);
  return 0;
}
```

`7 * 0x100000003` does not overflow, so the flag must be 0. Output:

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address, clang -O2, gcc -O2 | `0 30064771093` / `0 47244640289` / `2541551417488848539 9756278099559827811` |
| tcc -O0 | same as the hosts |
| tcc -O1 | `1 30064771093` / `1 47244640289` / `2541551417488848539 9756278099559827811` |
| tcc -O2 | same as -O1 (wrong) |
| tcc -Os | same as -O1 (wrong) |

The product `30064771093` is correct; only the overflow flag is wrong.

The IR of `f` after IR construction (`-dump-ir-passes=all`, `-O2`):

```
0000: T1 <-- P0 ADD P1        ; the ADD's dest was T0: lexpand's coalesced ASSIGN renamed it to T1
0001: T2 <-- T1 [ASSIGN]      ; low32
0002: T4 <-- T1 SHR #32
0003: T3 <-- T4 [ASSIGN]      ; high32
...
0020: CMP T0,#0               ; the overflow check's copy of the operand: T0 has no definition
0025: T24 <-- T22 OR T0       ; safe_a
0027: PARAM1[call_0] T24      ; UINT64_MAX / safe_a
```

**Pass:** none. The defect is in the IR the frontend builds (`tcc_ir_put`'s ASSIGN coalescing
during `lexpand`), not in an optimisation pass; `TCC_IR_EXEC` names no pass. `-O1` and up
differ from `-O0` only in which registers the allocator gives the undefined vreg.

**Function and line:** `source/frontend/gen/value/longlong.c:137` (`lexpand`, the `full = vtop`
ASSIGN that is allowed to coalesce; `longlong.c:57` in the lvalue branch cannot coalesce
because its source is an lvalue). The peephole is `source/ir/gen/put.c:404-406`
(`can_coalesce`), the rename `put.c:423-461`. The copies that lose their definition are
`source/frontend/gen/builtin/overflow.c:585-587`.

**Missing condition:** the vreg `lexpand` reads as the source of its first ASSIGN must have no
other reader, because the coalescer renames the producer's destination and leaves every other
reader of the old vreg without a definition.

## Also

The same defect with other operand values miscompiles at `-O0` as well, so the judge's
`o0` verdict is this bug, not a separate one:
`out/p5.c`, `out/v1.c`, `out/v2.c`, `out/v3.c`, `out/v4.c`, `out/x1.c`, `out/x3.c`,
`out/y1.c` (tcc -O0 prints a wrong overflow flag). `out/y3.c` is a second `hit`
(`p - q` instead of `p + q`). `out/y1.c` shows the second operand's copy (`b2`) is destroyed
the same way when the first operand is a constant, so lexpand's const branch emits no IR and
the second `lexpand`'s ASSIGN coalesces instead.

## Regression lock

none.

## Likely fix

Two places, in order of preference:

1. `source/ir/gen/put.c`, `can_coalesce`: also require that the source vreg has no reader
   other than this ASSIGN (the same single-use test the fusion passes use,
   `tcc_ir_vreg_has_single_use`), so no ASSIGN coalescing can leave a vreg undefined. This
   fixes the whole class; every other ASSIGN in the compiler goes through the same peephole.
2. `source/frontend/gen/value/longlong.c:137`: set `ir->prevent_coalescing` around the first
   ASSIGN as the two truncations already do (`longlong.c:155-158`, `212-215`), or check that
   `vtop->vr` appears nowhere else on the vstack. Cheapest, but it also gives up the
   coalescing of `full` with the UMULL that produces it in the 64x64 expansion.

Independently, `overflow.c:585-587` should park the two saved operands in stack temporaries as
`ovf_exact` already does (`ovf_spill`, `overflow.c:79-109` -- the comment there says exactly
why duplicating a lazily extended register pair is unsafe).

**Fix complexity:** M

## Second way

**Found:** 2026-12-07 (Sonnet review of `unary_builtin_overflow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The same coalescer defect (`source/ir/gen/put.c`, `can_coalesce`: no single-use test on the
source vreg), reached through a different ASSIGN: not `lexpand`'s, but the `gv_dup()` of the
signed 32->64 widening in `gen_cast` (`source/frontend/gen/type/cast.c:1220`). Here it
destroys the *stored result* of `__builtin_{add,sub}_overflow` with 64-bit operands and a
signed `short` / `signed char` result; the flag stays right.

`ovf_exact` (`source/frontend/gen/builtin/overflow.c:131`, called from
`unary_builtin_overflow` at line 510) builds the narrowed result `T` with
`gen_cast(res_type)` (line 205), duplicates it, and widens the copy back to 64 bits for the
`lo_bad` compare (lines 208-209). The widening's `gv_dup()` ASSIGN coalesces into the SAR
that defined `T`, renaming its destination; the original `T`, still on the vstack, is what
gets stored, and nothing defines it.

Reproducer (`out/k3.c`; `out/k1.c` is the same with `short` and sub):

```c
#include <stdio.h>
typedef long long ll; typedef unsigned long long ull;
__attribute__((noinline)) int g(signed char *r,ll a,ll b){ return __builtin_add_overflow(a,b,r); }
int main(void){ signed char s; int o=g(&s,0,40); printf("%d %d\n",o,s); o=g(&s,0,100); printf("%d %d\n",o,s); return 0; }
```

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address, clang -O2, gcc -O2 | `0 40` / `0 100` |
| tcc -O0 | `0 40` / `0 100` (right by chance) |
| tcc -O1, -O2, -Os | `0 -8` / `0 -8` |

With other operand values -O0 is wrong too (judge `o0`): `out/narrow.c`, `out/narrow2.c`,
`out/h1.c` to `out/h4.c`, `out/n16.c`, and the `f4` (`short`) / `f7` (`signed char`) rows of
`out/exact.c` (e.g. `3 + 4` into `short` stores `-8`). Unsigned narrow results are not affected
(no `gv_dup`: the high word is a constant 0).

IR of `g` in `out/k3.c` (`-O1`, `-dump-ir-passes=all`, first pass): `T13` is stored and never
defined; the SAR at 0019 was `T13 <-- T12 SAR #24` before the widening's ASSIGN `T14 <-- T13`
coalesced into it.

```
0018: T12 <-- T11 SHL #24
0019: T14 <-- T12 SAR #24
0020: T15 <-- T14 SAR #31
0021: T17 <-- T15 SHL #32
0022: T16 <-- T17 OR T14
0023: CMP T16,T0
...
0027: T20***DEREF*** <-- T13 [STORE]
```

Missing condition: the vreg `gv_dup()` copies (cast.c:1220) must have no other vstack reader
when its ASSIGN is allowed to coalesce. Fix #1 of this report (single-use test in
`can_coalesce`) covers it; a local fix is `prevent_coalescing` around the `gv_dup()` in the
signed widening, or spilling `T` in `ovf_exact` before duplicating it (inference: not tried).

## Second way: the short/signed-char result of `__builtin_{add,sub,mul}_overflow` (cast.c widening, not lexpand)

**Found:** 2026-12-08 (Sonnet review of `ovf_dup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The same ASSIGN-coalescing peephole (`source/ir/gen/put.c` `can_coalesce`, lines 404-406, no check that the
renamed producer's old vreg has no other reader) destroys the definition of the *truncated result* that
`unary_builtin_overflow` stores, when the result type is `signed char` or `short`. Here the coalesced ASSIGN is
not lexpand's but the one the int -> long long widening of the duplicated copy emits, so a fix limited to
`longlong.c:137` leaves this case wrong. Every level is wrong, -O0 included; the flag is right, the stored value
is whatever the register held.

`overflow.c:922-931` (`vpushv(vtop)` of `wide_result`, `gen_cast(&res_type)`, `vpushv(vtop)` of `truncated`,
`gen_cast(&wide_type)`) and the exact path's `ovf_exact` (`ovf_dup(0); gen_cast(res_type)` then
`ovf_dup(0); ovf_cast(ull)`, lines 204-210) duplicate the truncated value and widen the copy. The narrowing itself
is emitted (`SHL #16; SAR #16`), but the widening of the copy (`cast.c:1202`, `gv(RC_INT)`, inferred from the IR)
emits `T14 <-- T13 [ASSIGN]`, which coalesces into the `SAR #16` and renames its destination; the stored entry
still names `T13`, which nothing defines.

IR of `g` below at -O0 (`-dump-ir-passes=all`, first dump):
```
0010: T12 <-- T11 SHL #16
0011: T14 <-- T12 SAR #16      ; the dest was T13, renamed by the coalesced ASSIGN
0012: T15 <-- T14 SAR #31      ; widening of the copy for the compare
...
0018: T20***DEREF*** <-- T13 [STORE]   ; the stored value: T13 has no definition
```
-O0 code: `lsls r5, r3, #16; asrs r3, r5, #16` (the copy) then `strh r4, [r1, #0]` (r4 never written).

Reproducer `out/r2.c` (judge: o0; also `out/r1.c`, the exact path with a `long long` operand; `out/g2.c` sweeps
27894 wrong lines, all with a `signed char`/`short` result, flag always right):
```c
#include <stdio.h>
__attribute__((noinline)) int g(int x, int y, short *p) { return __builtin_sub_overflow(x, y, p); }
__attribute__((noinline)) int h(int x, int y, signed char *p) { return __builtin_add_overflow(x, y, p); }
int main(void) {
  short r = 0; signed char c = 0;
  int fl = g(5, 3, &r);
  printf("%d %d\n", fl, (int)r);
  fl = h(5, 3, &c);
  printf("%d %d\n", fl, (int)c);
  return 0;
}
```

| | output |
|---|---|
| clang (ASan+UBSan), clang -O2, gcc -O2 | `0 2` / `0 8` |
| tcc -O0 | `0 1` / `0 0` |
| tcc -O1 / -O2 / -Os | `0 0` / `0 0` |

`r1.c` (`__builtin_add_overflow(int, long long, signed char *)`, 1 + 2): hosts `0 3`, tcc -O0 `0 1`, -O1 up `0 0`.

Unsigned narrow results are not affected (their widening is a ZEXT with a constant high word, no ASSIGN).

Missing condition (same as the main report, other site): an ASSIGN may coalesce into the previous instruction only
when the previous destination has no other reader on the vstack; or `unary_builtin_overflow`/`ovf_exact` must
materialise `truncated` into its own vreg (`gv(RC_INT)` after `gen_cast(&res_type)`) before duplicating it.
