# branch_tidy NOPs a JUMP that a jump it just threaded still enters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (blind review of tcc_ir_branch_tidy) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_branch_tidy` counts the branches that enter each instruction (`refs[]`) once per round, then threads jumps, then
inverts `JUMPIF c -> L; JUMP X; L:` when `refs[JUMP] == 0`. Threading `A -> B -> C` (A, B, C all JUMP, A before B) retargets
A to C and decrements `refs[B]`, but never adds A's new reference to `refs[C]`; it only counted B's. When B is processed
later in the same sweep it is threaded on to C's target and decrements `refs[C]` to 0 while A still jumps to C. If C is
the JUMP of a `JUMPIF c -> L; C: JUMP X; L:` pair, the inversion NOPs C and A, which now lands on the NOP, falls
through into L instead of going to X.

The chain only reaches the pass when jump threading did not collapse it first (`-fno-jump-threading`: the post-RA loop
`jt:thread` in regalloc.c:631 and the pre-RA pass are both off). With the default flags I found no way to get three
JUMPs in a row past the post-RA threading loop (cross_jump and region_merge only create `JUMP -> non-JUMP`).

## Reproducer
Program: ~/.cache/tinycc-review/son55/cross_jump__tcc_ir_branch_tidy/out/e4.c (-O1, -O2, -Os, with the `#pragma comment(option,
"-fno-jump-threading")` the file carries; -O0 and clang/gcc agree; judge: hit, irexec names `branch_tidy`).
Without the pragma (out/e3.c: the same shape minus the cnt>6 exit) the judge says "same".

```c
volatile int sink;
volatile int cnt;
__attribute__((noinline)) void h(int n, int a)
{
H:
  if (cnt < n) goto BODY;
R:
  return;
BODY:
  cnt = cnt + 1;
  if (cnt > 6) { sink = 8; goto R; }
  if (a == 1) { sink = 1; goto B; }
  if (a == 2) { sink = 2; goto B; }
  sink = 3;
  goto H;
B:
  goto R;
}
```
main sets `sink = 0; cnt = 0; h(n, a); printf("%d,%d ", sink, cnt)` for n in 0..4, a in 0..3.
h(1, 1) must leave sink = 1, cnt = 1. Hosts and -O0: `0,0 0,0 0,0 0,0 3,1 1,1 2,1 3,1 3,2 1,1 2,1 3,2 ...`.
-O1, -O2, -Os: `0,0 0,0 0,0 0,0 3,1 8,7 8,7 3,1 3,2 8,7 8,7 3,2 ...` (a = 1 and 2 run the loop body again until cnt > 6).

IR before and after branch_tidy at -O2 (`-fno-jump-threading`):
```
0002: CMP T1***DEREF***,P0                 0002: CMP ...
0003: JMP to 5  if "<S"        (K)         0003: JMP to 22 if ">=S"
0004: JMP to 22                (C)         0004: NOP
0010: JMP to 4                             0010: JMP to 22
0014: JMP to 21                (A)         0014: JMP to 4        <- lands on the NOP, falls into 5
0018: JMP to 21                (A')        0018: JMP to 4
0021: JMP to 4                 (B)         0021: NOP
```

## Root cause
source/ir/cross_jump.c: tcc_ir_branch_tidy. Phase 1, lines 1967-1970: `tcc_ir_set_dest_imm32(ir, i, f, ...)` and
`refs[t]--` with no `refs[f]++` (f resolved over NOPs). The invariant "refs[x] >= number of branches entering x" holds only
while t's own JUMP still counts for f; processing t later does `refs[f]--` at the same lines. Phase 2 then trusts
`refs[j]` at line 1984 (`... || refs[j]) continue`) and NOPs j at line 2002. Round 1 trace: i=10 threads 10->4->22, refs[4]
2->1; i=14 threads to 4 (refs[21] 2->1), i=18 likewise (refs[21] 0); i=21 threads 21->4->22, refs[4] 1->0 although 14 and 18
target 4. Missing condition: refs[] is exact (every threaded branch counted at its new target) when phase 2 reads it.
TCC_DISABLE_PASS=branch_tidy removes the failure (the judge names the pass).

## Regression lock
none

## Likely fix
Count the new reference when threading: after line 1970 resolve `f` over NOPs and do `if (fr <= n) refs[fr]++`; or recompute
`refs[]` (the block at lines 1920-1944) between phase 1 and phase 2. Testing `is_jump_target` of j at line 1984 would also
stop it (phase 1 sets the flag on the new target, line 1969), but that flag stays set on jumps that died, so it would
also block legitimate inversions.

**Fix complexity:** S
