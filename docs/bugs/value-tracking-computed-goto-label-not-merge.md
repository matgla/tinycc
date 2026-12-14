# value_tracking keeps the fall-through constant at a label that `goto *p` also enters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_value_tracking__timed`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`vt_analyze` marks merge points from JUMP, JUMPIF, asm goto, switch tables and fall-through, but not from address-taken labels.
A constant set on the fall-through path is used after the label.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int m(int n){ int x = 0; void *p = &&L; int *q = &x; if (n) { *q = 5; goto *p; } *q = 9; L: return x + 7; }
int main(void){ printf("%d\n", m(0)); printf("%d\n", m(1)); return 0; }
```
`out/hl.c` (judge `hit`; also the last function `m` of `out/ij2.c`).

| | output |
|---|---|
| hosts, tcc -O0 | `16`, `12` |
| tcc -O1, -O2, -Os | `16`, `16` |
| tcc -O1, -O2, `TCC_DISABLE_PASS=value_tracking` | `16`, `12` |

## Root cause
Pass: `value_tracking`.
`source/opt/flat/scalar/value_tracking.c: vt_analyze` (117-200) marks merges from JUMP/JUMPIF back edges, asm goto,
SWITCH_TABLE and predecessor counts; for IJUMP it only sets `has_ijump` (186-187). `vt_step_gen_boundary` (1178)
resets the state only at `is_merge`. IR at -O1 after `value_tracking` (label `L` is 0010, the IJMP target):

```
0006: V0 <-- #5 [STORE]
0007: IJMP GlobalSym(1600)
0009: V0 <-- #9 [STORE]
0010: T2 <-- #16 [ASSIGN]        was T2 <-- V0 ADD #7
```

Missing condition: **a label whose address is taken is a merge point that clears constants, LEA maps and pending defs.**

## Regression lock
None.

## Likely fix
In `vt_analyze`, set `is_merge` for every instruction that is an address-taken label target.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `vt_handle_arithmetic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A label reached by `goto *p` is not a merge point for value_tracking. Constants known on the fall-through are folded
into arithmetic after the label, and a fold made before the label flows into the label's block.

## Reproducer
`out/cg2.c`: -O0 and hosts print `46`; -O1, -O2, -Os print `44`.

```c
#include <stdio.h>
__attribute__((noinline)) int g(int k){ void *p = &&L; int v; int *q = &v; int n = 0, r = 0; *q = 3;
L: r = r * 10 + (v + 1); n++; *q = n + 4; if (n < 2 + k) goto *p; return r; }
int main(void){ printf("%d\n", g(0)); return 0; }
```

`out/ij.c`: -O0 and hosts print `7`, `1`; -O1, -O2, -Os print `7`, `7`.

```c
#include <stdio.h>
__attribute__((noinline)) int g(int k){ static void *t[] = {&&A, &&B}; int w, v; w = 5; w = 6; v = 1;
  goto *t[k];
A: v = w + 1;
B: return v; }
int main(void){ printf("%d\n", g(0)); printf("%d\n", g(1)); return 0; }
```

`out/cg.c` is a further variant (45 expected, 44 got); `out/j2.c` (functions f, g) too.

| | cg2.c | ij.c |
|---|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `46` | `7 1` |
| tcc -O1, -O2, -Os | `44` | `7 7` |
| tcc -O1, `TCC_DISABLE_PASS=value_tracking` | `46` | `7 1` |

## Root cause
Pass: `value_tracking` (the disabling run). The lines below are from reading the source and the -O1 IR (`out/cg.ir`, `out/ij.ir`).
`source/opt/flat/scalar/value_tracking.c`, pass `value_tracking`. `vt_analyze` (line 117) never marks address-taken
labels in `is_merge`, and `vt_step_gen_boundary` (line 1190) does not reset state after IJUMP. `vt_handle_arithmetic`
then substitutes (lines 995-1005; `cg`: `T1 ADD V1` -> `T1 ADD #3`) or folds and records the
result through `vt_commit_binop_fold` (`ij`: `V1 <- #7`, forwarded past label B). It has no `has_ijump` test,
unlike ASSIGN-FOLD (line 1474).

Missing condition: no constant may survive into a block that a computed goto can enter.

## Regression lock
none

## Likely fix
In `vt_analyze`, set `is_merge` for every address-taken label (every IJUMP target) so the generation is reset there.

**Fix complexity:** S
