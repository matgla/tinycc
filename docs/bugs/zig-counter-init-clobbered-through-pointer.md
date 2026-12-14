# canonicalize_zig_counter moves the counter init onto A although a store through a pointer writes A's slot between the init and the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `canonicalize_zig_counter`) · **Reported by:** MiniMax-M4 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`canonicalize_zig_counter` turns `B = #imm` into `A = #imm` and deletes `A = B` at the loop header, so the counter must
start from that immediate when the loop is entered. Lines 222-227 look for a def or a read of A between the init and the
loop with `insn_mentions_vreg`, which only sees operands that *name* A's vreg. A store through a pointer that was handed
A's address does not name A, and it does reach A: with an address-taken local tcc keeps the variable in its frame slot, so
the store overwrites the moved init and the loop starts from the wrong value.

Wrong code at -O2 and -Os, plain C. With `TCC_DISABLE_PASS=ssa:loop_unroll` the init stays `V1 <-- #0` and the program is right.

## Reproducer

`loop_unroll__canonicalize_zig_counter/`a1d.c`:

```c
#include <stdio.h>
int sum;
int *gp;
void __attribute__((noinline)) reg(int *p) { gp = p; }
void __attribute__((noinline)) use(int v) { sum += v; }
void __attribute__((noinline)) f(int *out)
{
  int a, b;
  reg(&a);
  b = 0;
  *gp = 100;
  *out = 7;
  while (1) {
    a = b;
    if (!(a < 10)) break;
    use(a);
    a = a + 1;
    b = a;
  }
}
int main(void) { int out[1]; f(out); printf("%d %d\n", out[0], sum); return 0; }
```

| level | output |
|---|---|
| clang -O0 with ASan and UBSan, clang -O2, gcc -O2, tcc -O0, tcc -O1 | `7 45` |
| tcc -O2, tcc -Os | **`7 0`** |

Pass: `ssa:loop_unroll`. IR of `f` after it (the init now defines A, and the store through `gp` follows it):

```
0003: V0 <-- #0 [ASSIGN]                        was V1 <-- #0
0004: T1 <-- GlobalSym(1589)***DEREF*** [ASSIGN]
0005: T1***DEREF*** <-- #100 [STORE]            *gp = 100, i.e. a = 100
0008: CMP V0,#10
```

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `canonicalize_zig_counter`, lines 222-227: the scan `insn_mentions_vreg(ir, q, a)`
asks only whether an instruction names A's vreg in its dest, src1, src2 or (for MAC and indexed ops) operand 3. A store
through a pointer to A's slot names the pointer. The regression test `tests/ir_tests/796_zig_counter_init_clobbered_by_def.c`
pins the case of a direct def of A; the pointer case is not covered.

Missing condition: **no instruction between the counter's init and the loop may change A, a store through a pointer to A's slot included.**

## Regression lock

None. `tests/ir_tests/796_zig_counter_init_clobbered_by_def.c` locks the direct def only.

## Likely fix

In the scan at 222-227, refuse when A's address is taken (`tcc_ir_vreg_flag_addrtaken_get(ir, a)`, as
`late_unroll_candidate` already does at `loop_unroll.c:596`), or when a pointer to A left the function through a call
(`ir->captured_count`, static chain). The same test closes
[zig-counter-header-copy-loses-pointer-write](zig-counter-header-copy-loses-pointer-write.md), which is the same blind spot
inside the loop.

**Fix complexity:** S
