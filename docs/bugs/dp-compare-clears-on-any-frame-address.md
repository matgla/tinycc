# -Wreturn-local-addr: `if (p == &z)` clears p's frame address although p holds another local's

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `dp_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`dp_block` (source/ir/lifetime.c) uses `if (p == &x)` to tell paths apart: on the side where they differ, p is
taken not to hold a frame address any more. It does so for a comparison with ANY frame address, not only the one p
may hold, so `p = &x; if (p == &z) return 0; return p;` loses p and the returned local address is not reported at
any level. gcc -O2 -Wreturn-local-addr reports it.

## Reproducer
`out/b1.c`:
```c
// diag: -Wdangling-pointer -Wreturn-local-addr
#include <stdio.h>
int *g; int gi; long gl;
__attribute__((noinline)) int *f(int c) {
  int x = 1, z = 3;
  int *p = &x;
  if (p == &z) return 0;
  return p; // expect-warning: may return
}
int main(void){ printf("%d\n", f(1)!=0); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -Wreturn-local-addr -c`:

| | line 8 |
|---|---|
| expected (gcc -O2: `function returns address of local variable`) | warning |
| tcc -O0, -O1, -O2, -Os | no output |

Judge verdict `o0`. `out/a1.c` is the "may hold two" form: `p = &x; if (c) p = &y; if (p == &y) return h;
return p;` -- p can still be &x after the test; gcc warns, tcc says nothing at any level. Control: without the
compare (`int *p = &x; return p;`) tcc warns "'f' may return the address of a local variable (held in 'p')".

## Root cause
Pass: none (diagnostic, -Wreturn-local-addr / -Wdangling-pointer).
- source/ir/lifetime.c:8659-8673 (`dp_block`): `fa`/`fb` are tested only for their kinds (one side DP_VIA, the
  other DP_FRAME); the DP_FRAME side's variable (DP_OFVAR index) is never compared with what p may hold, and the
  per-variable bit cannot say which frame addresses p holds. `ne_clear` then drops p on the differing successor.
Missing condition: the clear holds only when the compared address is the ONLY frame address p may hold (the
test_dangling_pointer.py "compared_away" shape: p is either a non-frame value or &q, compared with &q).

## Regression lock
none

## Likely fix
Keep, per followed variable, the single frame variable it may point to (or "several"); clear on `p != &v` only when
that is exactly v. Without that information, do not clear when the DP_FRAME side is a different variable's address
than the one last assigned to p, and never when p was assigned on several paths.

**Fix complexity:** M
