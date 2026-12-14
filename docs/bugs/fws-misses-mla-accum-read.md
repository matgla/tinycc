# The write summary does not see a read in the accumulator operand of MLA

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_compute_func_write_summary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`upd` reads `*p` as the accumulator of a multiply-add and then stores to `*p`. The read scan looks at src1 and src2 only, so
the summary claims the 4 bytes as written before any read, and `dead_init_via_call` deletes the caller's initialisation.

## Reproducer

Program: `out/mla.c` (also `out/mla2.c`; `out/smla.c` with `short` factors; `out/two.c` reads through a second parameter `q`).

```c
#include <stdio.h>
int seen;
__attribute__((noinline)) void upd(int *p, int a, int b) { int r = a * b + *p; *p = 1; seen = r; }
__attribute__((noinline)) void f(int v) { int x[1]; x[0] = v; upd(x, 3, 4); }
int main(void) { f(42); printf("%d\n", seen); return 0; }
```

| | output |
|---|---|
| gcc, clang, tcc -O0 | `54` |
| tcc -O1, -O2, -Os | `12` |

With `-fno-dead-store-elim` (`out/mla_nd.c`) no summary is computed and the judge reports no difference.

IR of `upd` at the end of the passes (-O2):

```
0002: T4 <-- P1 MLA P2 + P0***DEREF***
0004: P0***DEREF*** <-- #1 [STORE]
```

In `f` the store of `v` to the slot (`StackLoc[-8] <-- T0 [STORE]`) is a NOP after `ZZ_dead_init_via_call`. The
summary of `upd` is computed after register allocation (`regalloc.c: run_post_alloc_passes`), where the MLA exists.

## Root cause

Pass: dead_init_via_call (no TCC_DISABLE_PASS name; gated by `-fno-dead-store-elim`, which also stops the summary), fed by `source/opt/flat/ipa/func_write_summary.c:tcc_ir_compute_func_write_summary`, lines
271-300. The loop visits `k = 1..2` (src1, src2). The accumulator of MLA and the other four-operand ops
(`pool[operand_base+3]`, see `tcc_ir_op_is_mac` at `tccir.h:291-295`) is never examined, so it sets neither `read_first` nor
`read_params`. `two.c` shows the second: the read through `q` does not block the claim on `p`.

Missing condition: every memory operand an instruction reads, the accumulator included, is counted before a later store claims bytes.

## Regression lock

None.

## Likely fix

In the read loop, also visit the accumulator of ops that have one (`tcc_ir_op_is_mac`) with the same
`read_params` / `read_first` handling. `dead_init_via_call.c`'s `slot_read` loop (`k < 3`) has the same shape; no program for it.

**Fix complexity:** S
