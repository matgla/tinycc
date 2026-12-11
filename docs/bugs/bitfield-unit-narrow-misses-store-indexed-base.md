# bitfield_unit_narrow deletes the merged word although a STORE_INDEXED still uses it as its base

**Status:** open · **Severity:** correctness (miscompile, write to a wild address) · **Found:** 2026-12-03 (verifying the card of `bfun_try_one`) · **Reported by:** claude-opus-5-5

## Summary

The value of the assignment `g = (g & ~255) | ...` is also the base of an indexed store. The pass counts one use of the merged
word, narrows the store and deletes the OR. The indexed store then goes through a register nobody has written.

## Reproducer

```c
#include <stdio.h>
#include <stdint.h>
unsigned arr[128] __attribute__((aligned(1024)));
unsigned g;
__attribute__((noinline)) void f(unsigned x, int i) {
  ((unsigned *)(uintptr_t)(g = (g & ~255u) | ((((g << 24) >> 24) + x) & 255u)))[i] = 77;
}
int main(void) { g = (unsigned)(uintptr_t)arr; f(8, 3); printf("%u %u\n", arr[5], g - (unsigned)(uintptr_t)arr); return 0; }
```

clang -O0 with ASan/UBSan (silent) and tcc -O0 print `77 8`; tcc -O1, -O2 and -Os end in a fault on QEMU (exit code 1).
With `TCC_DISABLE_PASS=bitfield_unit_narrow` -O2 prints `77 8`.
`TCC_IR_EXEC=200`: `f: after ZZ2_shl32: input 0: writes address 0xe26d2302, which the program never does`.

```
before:
0005: T5 <-- T0 OR T4
0006: GlobalSym(g)***DEREF*** <-- T5 [STORE]
0007: T5 <-- #77 STORE_INDEXED P1
after:
0003: GlobalSym(g)***DEREF*** <-- T3 [STORE]
0004: T5 <-- #77 STORE_INDEXED P1                 (T5 has no definition)
```

## Root cause

`source/opt/flat/memory/bitfield_unit_narrow.c`, `bfun_reads`: the destination counts as a read only when it `is_lval`. The base of
STORE_INDEXED is a plain `dest` and is a read. `bfun_sole_def` knows this and skips STORE_INDEXED; `bfun_reads` does not.
`bfun_sole_use(tr)` therefore answers `si`.

Missing condition: no STORE_INDEXED uses a removed or narrowed temp as its base.

## Regression lock

None.

## Likely fix

In `bfun_reads`, count the destination of STORE_INDEXED (and STORE_POSTINC) as a read. Not verified. STORE_POSTINC was not tried,
and neither was the loaded word `Tv` as the base of a STORE_INDEXED (the one attempt kept the old value in a VAR).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: bfun_reads in opt/flat/memory/bitfield_unit_narrow.c only needs to count the dest of STORE_INDEXED/STORE_POSTINC as a read.)
