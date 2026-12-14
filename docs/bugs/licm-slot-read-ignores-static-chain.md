# ssa:licm hoists the read of an array or struct that a nested function shares

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `licm_slot_addr_escapes`) · **Reported by:** claude-opus-5-5

## Summary

A direct read of a frame slot (`a[0]`, the first member of a struct) leaves a loop when no instruction of the **same function** hands
out the slot's address. An array captured by a nested function is reached through the static chain, without any such instruction.
Wrong code at -O1, -O2 and -Os, on both sides of the chain.

## Reproducer

The parent loops, the nested function writes:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n, int k)
{
  int a[2]; int s = 0;
  a[0] = k;
  __attribute__((noinline)) void g(void) { a[0] += 3; }
  do { g(); s += (a[0] * 7) ^ n; } while (--n > 0);
  return s;
}
int main(void) { printf("%d\n", f(4, 5)); return 0; }
```

`352` at -O0 and in gcc (-O0, -O2), `138` at -O1, -O2 and -Os. The same with a `struct` whose first member is read, and with
`call(g)` for `g()`, where `call` runs a function pointer (a trampoline, no SET_CHAIN in the loop).

The nested function loops, the address was taken in the parent:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n, int k)
{
  int a[2];
  a[0] = k;
  __attribute__((noinline)) int g(int m, int *p) { int s = 0; do { *p += m; s += (a[0] * 7) ^ m; } while (--m > 0); return s; }
  return g(n, a);
}
int main(void) { printf("%d\n", f(4, 5)); return 0; }
```

`346` at -O0 and in gcc, `138` at -O1, -O2 and -Os.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right with `TCC_DISABLE_PASS=ssa:licm`. clang has no nested
functions and gcc's sanitizer libraries are not installed here; the programs access initialised ints inside their array only.
The IR interpreter does not support nested functions.

## Root cause

```
0002: StackLoc[-12] <-- T1 [STORE]
0005: T5 <-- StackLoc[-12] MUL #7        hoisted
0007: SET_CHAIN
0008: CALL g                             writes StackLoc[-12] of this frame
```

`source/opt/flat/loop/licm.c`, `licm_slot_addr_escapes` (954): "address never taken: no pointer can name the slot" (1004) looks at the
instructions of this function only. A captured **variable** is safe, because the front end sets `addrtaken` on its vreg and
`licm_addr_taken` asks for it (814_licm_nested_captured_local); an array or a struct has no vreg and no flag.

Missing condition: **no other function names the slot through the static chain**.

## Regression lock

None.

## Likely fix

At the top of `licm_slot_addr_escapes`, the test other passes use (`sra.c:813`, `ptr_local_fwd.c:81`):
`if (ir->captured_count > 0 || ir->has_static_chain || tcc_state->nb_nested_funcs > 0) return 1;`. `has_static_chain` may be
redundant. Tests: both programs, and the trampoline.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: One early return (captured_count, has_static_chain, nb_nested_funcs) at the top of licm_slot_addr_escapes in opt/flat/loop/licm.c, the test sra.c:813 already uses.)
