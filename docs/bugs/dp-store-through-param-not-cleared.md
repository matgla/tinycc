# -Wdangling-pointer: `*pp = &x; *pp = 0;` is still reported as stored through 'pp'

**Status:** open · **Severity:** correctness (false positive diagnostic) · **Found:** 2026-12-11 (Sonnet review of `dp_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A frame address stored through a pointer parameter is reported at the store, so a later overwrite of the same cell
before the return does not withdraw the warning. The same shape with a global (`g = &x; ... g = 0;`) is accepted
(test_dangling_pointer.py "global_cleared"); gcc -O2 -Wdangling-pointer=2 says nothing for either.

## Reproducer
`out/a3.c`:
```c
// diag: -Wdangling-pointer -Wreturn-local-addr
#include <stdio.h>
int *g; int *garr[4]; int gi;
__attribute__((noinline)) void f(int **pp) {
  int x = 1;
  *pp = &x;
  *pp = 0;
}
int main(void){ int *r = &gi; f(&r); printf("%d\n", r==0); return 0; }
```

| | line 6 |
|---|---|
| expected (gcc -O2 -Wdangling-pointer=2: nothing) | no output |
| tcc -O0, -O1, -O2, -Os | `warning: the address of a local variable is stored through 'pp', which outlives 'f'` |

Judge verdict `o0`.

## Root cause
Pass: none (diagnostic, -Wdangling-pointer).
- source/ir/lifetime.c:8556-8571 (`dp_block`): a STORE of a frame address whose destination `dp_lasting_dest`
  classes as "through a parameter" (kind 2) warns on the spot; nothing follows the cell afterwards. Globals instead
  get a followed location (8574-8590, `dp_loc`) and are reported at function exit (8678-8696).
Missing condition: a store through a parameter that is overwritten with a non-frame value before every return must
not be reported; the decision belongs at the exits, as for globals.

## Regression lock
none

## Likely fix
Follow `*param` (param vreg + offset) as a location like a global's: set on a frame-address store, clear on any
other store to the same param/offset, report at exits; keep the on-the-spot warning for stores whose cell cannot be
followed (unknown offset).

**Fix complexity:** M
