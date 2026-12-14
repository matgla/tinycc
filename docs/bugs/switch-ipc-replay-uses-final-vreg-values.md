# Switch-IPC replay gives every store the vreg's value at return, not at the store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)
**Fix complexity:** M

## Summary
A replayed op whose source is known in the simulation is emitted with the value from the end of the simulated run.
If the vreg is redefined after the op (a loop), the replayed store writes the wrong value.

## Reproducer
`out/stale.c`:

```c
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int x)
{
  int i = 0;
  if (x > 100)
    goto mid;
top:
  g = i;
mid:
  i += 1;
  if (i < x)
    goto top;
  return 1;
}
__attribute__((noinline)) int c(void) { return f(5); }
int main(void)
{
  int r = c();
  printf("%d %d\n", r, g);
  return 0;
}
```

hosts and -O0: `1 4`. -O1: `1 4`. -O2 and -Os: `1 5`; with `TCC_DISABLE_PASS=ssa:switch_call_replace` -O2 gives `1 4` (QEMU, verified).
The IR of `c` after the pass holds five copies of `g <-- #5`.

## Root cause
Pass: ssa:switch_call_replace. `ssa:switch_call_replace`; `tcc_ir_opt_switch_call_replace:1162` builds one environment with
`rebuild_sim_env` (runs to RETURNVALUE), and `build_caller_src1`/`build_caller_src2` read it for every replayed op.

Missing condition: a replayed operand has the value it had at that execution of the op.

## Regression lock
none

## Likely fix
Have the simulator record each replayed op's known operand values alongside `replay_indices` and emit those.
This also removes `rebuild_sim_env`.

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a call with a constant argument is folded, each global store of the callee is replayed in the caller. The
simulator records only the op index of the store, not the value. The emitter reads the value from an environment
that holds the state at the *end* of the path. A register reassigned after the store gives the store the later value.

## Reproducer
```c
#include <stdio.h>
int a; int b = 1;
__attribute__((noinline)) int w(int x){ if (x == 99) { a = 1; return 5; } x = x + 2; a = x; x = x + 100; b = x; return 8; }
int main(void){ int r = w(5); printf("%d %d %d\n", r, a, b); return 0; }
```
Program: out/stale.c. Hosts, -O0, -O1: `8 7 107`. -O2 and -Os: `8 107 107`. With
`TCC_DISABLE_PASS=ssa:switch_call_replace`, -O2 and -Os give `8 7 107` (QEMU, `tcc_run`, verified; the IR below also re-dumped).

IR of `main` after `ssa:switch_call_replace`:
```
GlobalSym(a)***DEREF*** <-- #107 [STORE]     ; should be #7
GlobalSym(b)***DEREF*** <-- #107 [STORE]
```

## Root cause
Pass: ssa:switch_call_replace. `ssa:switch_call_replace`, `source/opt/flat/scalar/const_call_fold.c`:
- `tcc_ir_simulate_switch_func_ex` (line 735, also 699, 715, 760) records only `pc`.
- `tcc_ir_opt_switch_call_replace` then runs `rebuild_sim_env` over the whole path, and `build_caller_src1` /
  `build_caller_src2` read each replayed operand from that final environment.

Missing condition: a replayed op must use the operand values (and known/unknown state) its registers had at that
step of the simulation.

By reading, not reproduced: the same applies to a replayed ADD/SUB/ASSIGN with an unknown operand whose other
operand is reassigned later, and `map_callee_vreg` gives one caller temp to every definition of a callee register.

## Regression lock
None.

## Likely fix
Have the simulator return, for each replayed op, the resolved operands (`known` + value for src1 and src2) at the
time it is recorded, and let `emit_replay_op` use them. `rebuild_sim_env` can then be deleted.

**Fix complexity:** M
