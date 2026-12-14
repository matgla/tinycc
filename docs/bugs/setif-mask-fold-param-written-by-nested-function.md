# ssa:setif_mask_fold re-reads a parameter after a nested function has written it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `so_fold_cmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)


## Summary

`so_fold_cmp` rewrites `CMP t,#0` (t = a SETIF of `CMP a,b`) into a new `CMP a,b` at the later position. `so_stable` accepts
the PARAM `a` as constant because the function being compiled has no write to it and no `LEA` of it. A nested function writes
it through the static chain (`SET_CHAIN` / `CALL`), so the new compare reads the new value of `a`.

## Reproducer

`out/nest.c` (clang has no nested functions, so the hosts get the same program with a pointer):

```c
__attribute__((noinline)) int f(int a, int b)
{
  void g(void) { a += 10; }
  int t = a < b;
  g();
  return (t == 0) * 100 + a;
}
/* f(i, 3) for i = -12, -9, ... 9 */
```

| level | output |
|---|---|
| hosts (gcc, clang: the `#else` pointer version), tcc -O0 | -2 1 4 7 10 113 116 119 |
| tcc -O1, -O2, -Os | -2 1 **104 107 110** 113 116 119 |

IR at -O1 after `ssa:setif_mask_fold`:

```
0000: NOP                     (was CMP P0,P1)
0004: CALL g                  (SET_CHAIN)
0005: CMP P0,P1               (was CMP V0,#0)
0006: T0 <-- (cond=0x9d)
```

With `TCC_DISABLE_PASS=ssa:setif_mask_fold` the output matches the hosts.

## Root cause

Pass: `ssa:setif_mask_fold` (shown: `TCC_DISABLE_PASS=ssa:setif_mask_fold` gives the host output at -O1, -O2 and -Os).

`source/opt/ssa/scalar/setif_or_taut.c`: `so_stable` (PARAM branch, lines 95-101: `so_vreg_ever_written` and `ir_opt_vreg_address_taken_between` only), reached from `so_from_setif` -> `so_snapshot`; used by
`so_fold_cmp`, which re-emits the compare at lines 437-438. That these two tests miss the static-chain write is read from the code (inference); the pass itself is shown by the disabling run.

Missing condition: **a PARAM whose compare is re-emitted elsewhere is not captured and written by a nested function.**

Same class as `docs/bugs/phi-copies-param-written-by-nested-function.md`, in a different pass and function.

## Regression lock

None.

## Likely fix

In `so_stable`, reject a PARAM that is captured by a nested function (the vreg's captured / address-taken flag, not only a
`LEA` scan). A shared "parameter holds its entry value" helper would also serve `phi_param_is_stable`.

**Fix complexity:** S
