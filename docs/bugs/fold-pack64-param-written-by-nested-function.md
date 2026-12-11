# ssa:fold takes a parameter written by a nested function as unwritten and reads it after the call

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gvn_try_assign_widen`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`(long long)p` of a parameter is a PACK64 whose low word is `p`.  A later read of that low word is rewritten into a
read of `p` itself when `p` is "unwritten".  A nested function writes `p` through the static chain, with no
instruction in the parent naming it as dest and no LEA, so the rewritten read, placed after the call, sees the new
value.  The high word is still the old one.

## Reproducer

`out/n1.c`:

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI long long f(int p)
{
  long long a = p;
#ifdef __clang__
  p += 5;
#else
  void in(void) { p += 5; }
  in();
#endif
  return a * 1000 + p;
}
int main(void) { printf("%lld\n", f(-4)); return 0; }
```

Hosts and tcc -O0: `-3999`.  -O1, -O2, -Os: `-4294967294999` (a = 0xFFFFFFFF00000001: old high word, new low word).

`out/n2.c` is the same with `if (z) p = 0;` before the return (a direct write to `p`): correct at every level.
`out/c.c` is the same function; `out/x3.c` (`f`: the nested function is called under a condition, `(long long)v`
before and after it) prints `12000012` at -O1/-O2/-Os for the hosts' `7000012`; `out/a.c` prints the n1.c case as
its eighth line. All are fixed by `TCC_DISABLE_PASS=ssa:fold,ssa:guard_collapse` (n1.c at -O1 and -O2; a.c, c.c, x3.c at
-O1) and by `gen:cprop_assign`.

## Root cause

Pass: ssa:fold (rule `fold_assign_lo_word`). `source/opt/ssa/scalar/fold.c`: `fold_param_unwritten` (lines 1438-1454),
used by `fold_word_stable` (1459-1464) for `fold_assign_lo_word` (1484-1500). It looks for a direct dest write and for
a LEA (`ir_opt_vreg_address_taken_between`) only.

IR of `f` at -O1 (n1.c), before ssa:fold: `0002: T17 <-- P0 PACK64 T1` / `0004: SET_CHAIN` / `0005: CALL` (the nested
function) / `0007: T3 <-- T17 [ASSIGN]` / `0010: T6 <-- T3 UMULL #1000`. After ssa:fold, 0007 is `T3 <-- P0 [ASSIGN]`,
a read of `p` after the call; the next ssa:cprop makes 0010 `T6 <-- P0 UMULL #1000`. The high word (`T1 <-- P0 SAR #31`,
before the call) is the old one.

`TCC_DISABLE_PASS=ssa:fold` alone does not remove the failure: `source/opt/ssa/cfg/guard_collapse.c:36` calls
`ssa_opt_fold` itself, and the dump then shows the same rewrite of 0007 after `ssa:guard_collapse`. Disabling both does
remove it. `gen:cprop_assign` also removes it (it removes the copies that expose the PACK64; not a cause).
`cprop_param_constant` (`cprop.c:503`) relies on the `addrtaken` flag in a similar way and should be checked with the
fix (not shown to fail).

Missing condition: a PARAM captured by a nested function is not unwritten, because a call can write it.

## Regression lock

None.

## Likely fix

In `fold_param_unwritten`, return 0 when the function has SET_CHAIN or INIT_CHAIN_SLOT (as `gvn.c` does for
`param_mutated`), or when the parameter is captured.

**Fix complexity:** S
