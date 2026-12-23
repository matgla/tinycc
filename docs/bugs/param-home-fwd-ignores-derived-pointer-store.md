# param_home_fwd forwards a parameter word over an indexed write through a derived pointer

**Status:** closed (already fixed on HEAD: `source/opt/flat/memory/param_home_fwd.c` uses `tcc_ir_frame_object_at` for address operands; all 3 reproducers pass at `-O2` in QEMU: `1 0 0 0 0 0`, `9 6`, `2099`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_param_home_fwd`, reducing the open `gcc.dg/20020607-1.c` IR-check alarm) · **Reported by:** Kimi (exact model version unavailable)

## Summary

A by-value struct parameter's word is treated as immutable when its address is derived from the struct base rather than from that word. A later `STORE_INDEXED` through the derived pointer writes the word, but `param_home_fwd` still forwards the incoming PARAM value and removes the entry store. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>

typedef struct {
  int high;
  int low;
  char overflow;
} Num;

__attribute__((noinline)) static Num num_eq(Num lhs, Num rhs)
{
  lhs.low = lhs.low == rhs.low && lhs.high == rhs.high;
  lhs.high = 0;
  lhs.overflow = 0;
  return lhs;
}

int main(void)
{
  Num a = {1, 2, 7};
  Num b = {3, 4, 9};
  Num x = num_eq(a, a);
  Num y = num_eq(a, b);
  printf("%d %d %d %d %d %d\n", x.low, x.high, x.overflow, y.low, y.high, y.overflow);
  return 0;
}
```

Run with `/tmp/tinycc-review/chk.sh -p param_home_fwd /tmp/tinycc-review/param_home_fwd/param_home_fwd_2.c`.

Host clang with address/undefined-behavior sanitizers and tcc -O0 print `1 0 0 0 0 0`. tcc -O1, -O2 and -Os print `1 0 7 0 0 7`. -O2 with `TCC_DISABLE_PASS=param_home_fwd` prints `1 0 0 0 0 0`. The IR interpreter independently reports `num_eq: after param_home_fwd: input 0: memory differs at event 0, return (at 22)`.

## Root cause

Immediately before the pass:

```
0001: StackLoc[-12] <-- P3 [STORE]
0015: T5 <-- Addr[StackLoc[-20]]
0016: T5 <-- #0 STORE_INDEXED #8
0019: T8 <-- StackLoc[-12] [LOAD]
```

After it:

```
0001: NOP
0016: T5 <-- #0 STORE_INDEXED #8
0019: T8 <-- P3 [LOAD]
```

The candidate home is only `[-12,-8)`. `source/opt/flat/memory/entry_store_prop.c:1760-1765` rejects a direct address only when that address itself overlaps `[lo,hi)`. `Addr[StackLoc[-20]]` is outside the range, so it is ignored. The following `STORE_INDEXED #8` writes `-12`, but its destination is pointer TEMP `T5`, not a direct STACKOFF, and the operand scan at `entry_store_prop.c:1739-1784` never resolves it. The load at 19 is therefore replaced with stale `P3`, and the entry store is removed.

Missing condition: **every pointer derived from a frame address, including one based before or after the candidate word, must be resolved through arithmetic and indexed accesses, or conservatively invalidate the candidate**.

## Second shape: a plain STORE through a joined pointer

Added 2026-12-03 by claude-opus-5-5. No `STORE_INDEXED` writes the home here, and the pointer is the join of two addresses, so a fix
that resolves only constant indexed stores would leave it wrong:

```c
#include <stdio.h>
struct S { int a, b, c; };
int g = 50;
__attribute__((noinline)) int f(struct S s, int k) {
  s.a = 1; s.b = s.b == k;
  int *q = k ? &s.c : &g;
  *q = 9;
  return s.c;
}
int main(void) { struct S s = {4, 5, 6}; printf("%d %d\n", f(s, 5), f(s, 0)); return 0; }
```

Host clang with the sanitizers and tcc -O0 print `9 6`; -O1, -O2 and -Os print `6 6`; -O2 with `TCC_DISABLE_PASS=param_home_fwd`
prints `9 6`. Only the home at -4 is left; the pointer is `Addr[StackLoc[-12]] ADD #8`.

## Third shape: a plain STORE through `&s.b + k`

Added 2026-12-03 (review of cprop.c's OPT_GEN_SSA passes, claude-sonnet-5-5): the pointer is the member's address plus a
run-time offset, written with a plain store. Prints 2099 at -O0 and 2002 at -O1, -O2 and -Os; the wrong value is already in
the IR after param_home_fwd, before cprop.

```c
#include <stdio.h>
struct S { int a, b, c, d, e; };
__attribute__((noinline)) int f(struct S s, int k) {
  int *p = &s.b + (k & 1);
  int x = s.b;
  *p = 99;
  int y = s.b;
  return x * 1000 + y;
}
int main(void) {
  struct S s = {1,2,3,4,5};
  printf("%d\n", f(s, 0));
  return 0;
}
```

## Regression lock

None. The originating alarm is listed in `docs/bugs/queue_gcc_dg.md` for `gcc.dg/20020607-1.c:num_equality_op`.

## Likely fix

Track frame-pointer TEMP definitions and displacements through the scan, and invalidate on overlapping reads/writes through them. A conservative alternative is to abandon candidates when derived/indexed frame accesses can reach their containing object; checking only the direct base address against `[lo,hi)` is insufficient. Add this reproducer as an IR test and verify the original `20020607-1.c` alarm disappears.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_param_home_fwd (opt/flat/memory/entry_store_prop.c:1739-1784) must track frame-pointer TEMP definitions and displacements through the scan so an indexed or joined pointer into the parameter's object invalidates the home.)
