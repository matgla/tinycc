# ra: a pointer diamond in a loop (`if (c == i) p = &x;` else `p = &g`) loses its copy after regalloc: the store through `p` goes nowhere

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `dce_dead_var_stores`, found by a program meant for it) · **Reported by:** GLM-5.4 (pass confirmed by claude-opus-5-5)

## Summary

`-O2` and `-Os` only (`-O0`, `-O1` right). A local pointer `p` that carries `&g` into
the loop and is replaced by `&x` on one iteration stores through a register that
nobody set: the store `*p = v + i` writes neither `g` nor `x`.

## Reproducer

Program (`out/b3_f3.c` of the review):

```c
#include <stdio.h>
int g1 = 10;
__attribute__((noinline)) void f(int c, int v) {
  int x = 1;
  int *p = &g1;
  int i;
  for (i = 0; i < 3; i++) { if (c == i) p = &x; *p = v + i; }
}
int main(void) { f(1, 5); printf("%d\n", g1); return 0; }
```

Hosts (clang ASan/UBSan, clang -O2, gcc -O2) and tcc -O0, -O1 print `5`; tcc -O2 and -Os print `10`.
Judge: `hit`, `irexec: regalloc`.

IR of `f` (`-dump-ir-passes=all`, after `ra:backedge_phi_hoist`, registers already assigned):

```
0001: T4 <-- GlobalSym(g1)
0007: CMP P0,T5
0008: JMP to 11 if "=="
0009: T3 <-- T4 [ASSIGN]      ; p = p (the &g1 value)
0010: JMP to 13
0011: T8 <-- &V0
0012: T3 <-- T8 [ASSIGN]
0014: T2 <-- P1 ADD T5
0015: T3***DEREF*** <-- T2 [STORE]
0020: T4 <-- T3 [ASSIGN]
```

after the last dump of the pipeline (`ra:redundant_cmp`, which is after the jump threading loop):

```
0008: JMP to 14 if "!="       ; inverted, retargeted past the copy
0009: NOP                     ; T3 <-- T4 gone
0010: NOP
0011: NOP                     ; T8 <-- &V0 gone
0012: NOP                     ; T3 <-- T8 gone
0014: T2 <-- P1 ADD T5
0015: T3***DEREF*** <-- T2 [STORE]
```

## Root cause

Backend, post-regalloc: `tcc_ir_backend_regalloc_pipeline` (`source/backend/generators/regalloc.c`, `run_ssa_and_post_ra_passes`):
the copy disappears between the dump after `ra:backedge_phi_hoist` and the dump after
`ra:redundant_cmp`. In that window the only pass that inverts a JUMPIF and NOPs the
copies behind it is `tcc_ir_opt_post_ra_forward_diamond` (`source/opt/flat/cfg/if_convert.c:832`),
run from `run_ssa_and_post_ra_passes`. It NOPs `T3 <-- T4` because it takes the copy for a
coalesced no-op (lines 883-906: the *last* `ls.intervals` entry whose `vreg` equals dest and
src must have the same `r0/r1`). `T3` is defined on both arms and in the loop, so its live
range is split; one interval per vreg is compared, and the register that the store at 0015
actually reads on the `!=` path is not the one the comparison saw. Confirmed: the dump after the new `ra:fwd_diamond` step is the first without `T3 <-- T4`, and with
`TCC_DISABLE_PASS=ra:fwd_diamond` (knob added 2026-12-03) the copy stays and `f` is right; without it `f` compiles to a
bare `bx lr` at -O2 (the loop and its store are gone).

**Missing condition:** a copy may be NOP'd only if dest and src hold the same physical
register at that instruction on the path through it (every interval of both vregs covering
the index), not if any one interval of each names the same register.

## Regression lock

none.

**Likely fix:** in `tcc_ir_opt_post_ra_forward_diamond` look the interval up by
(vreg, instruction index) (the split interval that covers `i + 1 + j`) for both operands,
refuse when a vreg has more than one interval or is spilled, and keep the existing
`phi_pinned` marking. If the window shows that another pass of the threading loop removes
the copy, the same condition belongs there.

**Fix complexity:** S
