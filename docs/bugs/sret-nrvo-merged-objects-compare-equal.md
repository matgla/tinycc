# sret_nrvo merges two live objects whose addresses are compared

**Status:** closed (fixed 2026-12-24: `nrvo_uses` marks inspecting instructions whose operands carry addresses of two or more tracked objects (`val & (val - 1)`) as escapes when `borrow_calls` is set) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verifying the card of `nrvo_uses`) · **Reported by:** claude-opus-5-5

## Summary

`u = t;` with `u` returned: `t` and `u` get the same bytes of `*P0` when neither's bytes are needed while the other's change. A comparison
of their addresses is no access and no escape, so it does not stop the merge, and `&t == &u` becomes true. Both objects live until the
function ends (C17 6.2.4p6), so their addresses must differ (6.5.9p6). Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
struct R { int a[64]; };
__attribute__((noinline)) struct R f(int k)
{
  struct R t, u;
  int *q = &t.a[k - 5];
  for (int i = 0; i < 64; i++) t.a[i] = k + i;
  u = t;
  u.a[0] = 70;
  u.a[1] = q == &u.a[0];
  return u;
}
int main(void) { struct R r = f(5); printf("%d %d\n", r.a[0], r.a[1]); return 0; }
```

`70 0` at -O0, in gcc -O0 and -O2, and in clang -O0 (`-fsanitize=undefined,address` silent); **`70 1`** at -O1, -O2 and -Os. Right with
`TCC_DISABLE_PASS=sret_nrvo`. `TCC_IR_EXEC=200`, -O1: `after sret_nrvo: input 49: memory differs at event 0`.

The same with `uintptr_t d = (uintptr_t)q ^ (uintptr_t)&u.a[0]; if (d) ...`, with both pointers chosen by `?:`, and when `t` is filled by a
call that returns a struct. Through a `static int same(int *a, int *b)` the result is right: the call is an access to both objects.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## Root cause

`TCC_NRVO_DBG=1`: `f: built in *P0, 2 objects`. After the pass:

```
0001: T0 <-- P0 [ASSIGN]                    was &t
0004: V0 <-- T0 ADD T2                      q
0027: T13 <-- P0 [ASSIGN]                   was &u.a[0]
0028: CMP V0,T13
```

`source/opt/flat/memory/sret_nrvo.c`: `nrvo_uses` drops the value of a CMP, TEST_ZERO, JUMPIF or SETIF (`nrvo_inspects`, 656 and 940), and
an address held in a vreg is no reference. `nrvo_merge_ok` (2002) asks only whether an address escapes and whether the bytes conflict.

Missing condition: **no instruction makes the address of one merged object visible relative to the other's**.

## Regression lock

None.

## Likely fix

Not tried. In the merge analysis (`borrow_calls`), count an inspecting instruction whose operands together carry the addresses of more than
one tracked object as an escape. The XOR case is covered by the same test, because its result carries both. A comparison with 0, or
with the end of the same object (`p < t.a + 64`), carries one object and must not stop the merge. An end address needs care: `&t.a[64]`
folded to a frame offset lies outside `[lo, hi)` and carries no object, or that of the next one.

## Not verified

Other passes that give two objects the same bytes (`param_copy_alias`, `frame_colour`) were not tried with a comparison.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: The merge analysis (borrow_calls, nrvo_merge_ok) in sret_nrvo.c needs a new rule: an inspecting instruction whose operands carry the addresses of two tracked objects counts as an escape, with care for one-object and end-address cases.)
