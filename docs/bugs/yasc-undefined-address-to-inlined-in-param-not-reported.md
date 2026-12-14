# -Wlifetime: `&x` of an `= undefined` variable passed to an inlined callee's `in` / `inout` parameter is not reported at -O1 and up

**Status:** open · **Severity:** correctness (missing diagnostic: yasc enforced initialization, level dependent) · **Found:** 2026-12-13 (Sonnet review of `un_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A real call that gives `&x` (`x` declared `= undefined`, not yet written) to a parameter that may read it is an error.
When the callee is inlined the call disappears, the address is bound to a parameter variable, and nothing is said.

## Reproducer
`out/i1.c` (judge `hit`; `out/i3.c` is the `inout` form, also `hit`):
```c
// diag: -Wlifetime
#pragma yasc
volatile int g;
static inline int rd(int *p) { return *p; }
int f(void);
__attribute__((noinline)) int f(void)
{
  int x = undefined;
  g = rd(&x); // expect-error: 'x' has no value yet
  return 1;
}
int main(void) { return f(); }
```
| | line 9 |
|---|---|
| tcc -O0 | `error: 'x' has no value yet where it goes to parameter 1 of 'rd', which may read it: ...` |
| tcc -O1, -O2, -Os | nothing |
| tcc -O1 `-fno-inline-small-functions` | the error, as -O0 |

`i3.c`: `static inline void bump(inout int *p) { *p += 1; }`, `bump(&x);`: same table. Control `out/i4.c` (`rd` is
`noinline`, a real call) is reported at every level.

## Root cause
Pass: inline-small-functions is the trigger (shown by the option), the defect is in the IR check on the raw IR. At -O1
`bump(&x)` is `T0 <-- &V0; V1 <-- T0 [STORE]`
(V1 the inlined parameter). source/ir/lifetime.c:
- `un_check` line 7886-7895: that use of T0 is not an `out` / `?out` binding, so `tuse` gets 2 ("goes somewhere else").
- `un_addr_insn` line 7647: for `yundef` a 2 calls `un_addr`, which by design says nothing for `= undefined`
  (line 7500) and marks `x` set (the "checked where it goes" case is `FUNCPARAMVAL` only, line 7666).
- `un_note_outparams` (line 7757) records inlined `out` / `?out` parameters only, so an inlined `in` / `inout`
  pointer parameter cannot be told from a plain copy.

Missing condition: binding `&v` to an inlined callee's parameter that may read it must be checked like the real
call's argument (`un_param_kind == 2`).

(Read from the source; the option run shows only that inlining is the trigger.) Related, other check and other
direction: docs/bugs/lifetime-inlined-out-param-address-untracked.md.

## Regression lock
none

## Likely fix
Record inlined yasc pointer parameters that are not `out` (a third bit in `un_outparam`, or a second bitmap), and let
`un_addr_insn` treat the ASSIGN / STORE to one like `un_param_kind == 2`, reporting the callee and parameter number.

**Fix complexity:** M
