# ssa:deref_indexed moves a load above a direct write to an address-taken local

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `di_try`) · **Reported by:** claude-sonnet-5-5

## Summary

`ssa:deref_indexed` moves the load of a dereferenced operand from its consumer up to the ADD that forms the address. A direct
write `x = v` between the two, to a local whose address is taken, is not seen as a memory write. If the pointer names `x`, the
consumer gets the old value. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#define N __attribute__((noinline))
N int f(int *a, int i, int v, int c) { int x = 1; int other = 100; int *p = c ? &x : &other; int *q = p + i; x = v; return v + *q; }
int main(void) { printf("%d %d\n", f(0, 0, 7, 1), f(0, 0, 9, 0)); return 0; }
```

`14 109` with clang (-O0, UBSan and ASan silent) and tcc -O0; `8 109` at -O1, -O2 and -Os; `14 109` at -O2 with
`TCC_DISABLE_PASS=ssa:deref_indexed`. `TCC_IR_EXEC=200` at -O2: `f: after ssa:deref_indexed: input 11: returns 0xe, was 0x1a`.

Also run, each `noinline`, with `other = {50, 60}` global and `c = 1`, `i = 0`, `v = 7`:

| body | -O0 | -O1/-O2/-Os |
|---|---|---|
| `x = 1; p = c ? &x : a; q = p + i; x = v * 3; return v + *q;` | 28 | 8 |
| `x = 1; p = c ? &x : a; q = p + i; x = v; return v ^ *q;` | 0 | 6 |
| `x = 1; p = (char *)keep(&x); q = (int *)(p + off); x = v; return v + *q;` (register form, `off = 0`) | 14 | 8 |

The displacement form (`base + #k`):

```c
static int *keep(int *p) { static int *volatile s; s = p; return s; }
N int a(int v) { int x = 1; int *p = keep(&x + 1); int *q = &p[-1]; x = v; return v + *q; }
```

`a(7)` is `14` at -O0 and in clang (sanitizers silent), `8` at -O1, -O2 and -Os.

x86_64 (`x86_64-tcc -B.`) has it too, in the shift form: the first program prints `8 109` at -O2, `14 109` with the pass
disabled.

`keep` returns its argument through a `static int *volatile`. Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -w -O1"`.

## Root cause

```
before                              after ssa:deref_indexed
0011: T8 <-- T4 ADD T1              0011: T9 <-- T4 LOAD_INDEXED P1
0012: V0 <-- P2 [LOAD]              0012: V0 <-- P2 [LOAD]        x = v
0014: T3 <-- P2 ADD T8***DEREF***   0014: T3 <-- P2 ADD T9
```

`source/opt/ssa/memory/deref_indexed.c`, `di_try` (193): `ir_range_safe(ir, add_idx, i, ...)` rejects `IR_HZ_MEM_WRITE`,
`IR_HZ_DEST_LVAL` and `IR_HZ_DEST_STACKOFF`. The write to `x` has none of them: its destination is the VAR vreg `V0`, not an
lvalue and not a STACKOFF operand, and the opcode (LOAD here) only reads.

Missing condition: **no instruction between the ADD and the consumer writes a variable that a pointer can name**.

## Regression lock

None. `tests/ir_tests/975_deref_indexed.c` has a store through a pointer between the address and the use, not a direct write.

## Likely fix

In `di_try`, also refuse when an instruction in `(add_idx, i)` has a destination vreg that is address-taken (the live
interval's `addrtaken`, as `barrel_shift.c` asks for its shift source). Other callers of `ir_range_safe` that move a read
through a pointer may need the same; not checked.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: di_try (opt/ssa/memory/deref_indexed.c) must also refuse when an instruction between the ADD and the consumer writes an addrtaken vreg.)
