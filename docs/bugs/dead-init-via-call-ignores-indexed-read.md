# dead_init_via_call deletes a store that an indexed load reads before the call

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second look at the open reports with the IR interpreter) · **Reported by:** claude-opus-5-5

## Summary

Between a store to a local and the call that overwrites it, only operands that name the stack slot as an lvalue count as reads.
`x[i]` is a `LOAD_INDEXED` with the array's address as a value, so it does not count, and the store goes. Plain C, wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
volatile int zero;
__attribute__((noinline)) void set(int *p) { p[0] = 1; }
__attribute__((noinline)) int f(int n)
{
  int x[2] = {5, 6};
  x[0] = n;
  int t = x[zero];
  set(x);
  return t;
}
int main(void) { printf("%d\n", f(4)); return 0; }
```

`4` at -O0 and in clang with `-fsanitize=address,undefined` (silent); `0` at -O1, -O2 and -Os. Run with
`python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right when `tcc_ir_opt_dead_init_via_call` returns at once (patched build).
`TCC_IR_EXEC=200`: `after ZZ_dead_init_via_call: input 21: returns 0xc17fda2a, was 0x335a24a0 (at 10)`.

## Root cause

`source/opt/flat/memory/dead_init_via_call.c`, `tcc_ir_opt_dead_init_via_call`, the loop that sets `slot_read`: `if (!op.is_lval) continue;`, with
the comment "addr-of is covered by the summary". The summary covers the address given to the call, not other uses of the address.

Missing condition: **no instruction between the store and the call uses the slot's address, except the call's own arguments**.

A load through a pointer in a vreg or a global (`*q`, `*(gp = x)`) came out right in the programs tried, because an earlier pass forwarded the value;
the loop has no test for it.

## Regression lock

None.

## Likely fix

Not built. Treat a use of the object's address (a non-lvalue `STACKOFF`, `LEA`, the base of an indexed access), and any load through
a pointer, between the store and the call as a read, except the `FUNCPARAMVAL`s of that call.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The slot_read loop in tcc_ir_opt_dead_init_via_call (opt/flat/memory/dead_init_via_call.c) must count a non-lval STACKOFF address as a read, except the call's own FUNCPARAMVALs.)
