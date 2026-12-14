# ssa:load_cse keeps a global's value at a join that a loop with two entries runs again

**Status:** open · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-03 (verifying the card of `lcse_join_filter_globals`) · **Reported by:** claude-opus-5-5

## Summary

`lcse_join_filter_globals` never looks at the body of the join itself. It relies on a test for a back edge that sees only natural
loops. With a `goto` into the loop the join runs again after its own store, and the load still gets the value from before the loop.

## Reproducer

```c
#include <stdio.h>
int g = 3;
__attribute__((noinline)) int f(int c, int n, int x)
{
  int s = g;
  if (c)
    goto p;
b:
  s = s * 10 + g;
  g = x;
p:
  if (--n > 0)
    goto b;
  return s;
}
int main(void) { printf("%d\n", f(0, 3, 5)); return 0; }
```

clang -O0 with ASan and UBSan, gcc -O2 and tcc -O0 print `3355`; tcc -O1, -O2 and -Os print `3333`. With
`TCC_DISABLE_PASS=ssa:load_cse_join` -O2 prints `3355`.
`TCC_IR_EXEC=200`: `f: after ssa:load_cse: input 56: returns 0x6f, was 0xbea3ea2 (at 13)`.

```
0000: T7 <-- GlobalSym(g)***DEREF*** [LOAD]
0002: JMP to 8  if "!="
0003: T0 <-- T6 MUL #10
0004: T4 <-- T7 [ASSIGN]                  was: T4 <-- GlobalSym(g)***DEREF*** [LOAD]
0007: GlobalSym(g)***DEREF*** <-- P2 [STORE]
0011: JMP to 3  if ">S"
```

## Root cause

`source/opt/ssa/memory/load_cse.c`, `lcse_join_filter_globals`. Here `b` is the block at 3 and `p` the block at 8; the block at 0 is the
immediate dominator of both.

- Lines 1380-1382 give up when `b` **dominates** a predecessor. `b` does not dominate `p`, because the `goto` enters at `p`.
- Line 1403 (`p == idom || p == b`) then skips `b` as a predecessor of the region block `p`, so the store at 7 is never seen.

Missing condition: no block of the region has `b` as a predecessor.

## Regression lock

None in the test suite. `scripts/cfg_exhaust.py --blocks 4` compiles all graphs of up to 4 blocks with reads and writes of one global: 550 of
22203 functions are wrong at -O1, -O2 and -Os, none at -O0, and none with `TCC_DISABLE_PASS=ssa:load_cse_join`. A fix has to bring it to 0.

## Likely fix

At line 1403 return 0 when `p == b`. The region is closed under predecessors, so this finds every cycle through `b`; the test at
1380 then only answers earlier. Not verified.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: In lcse_join_filter_globals (opt/ssa/memory/load_cse.c:1403) return 0 when a predecessor of a region block is the join block itself.)
