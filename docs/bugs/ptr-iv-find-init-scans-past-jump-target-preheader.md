# ssa:ptr_iv_exit_subst takes the init of a pointer IV from before a merge: ptr_iv_find_init scans back past a preheader that is itself a jump target

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (review card of `ptr_iv_find_init`) · **Reported by:** GLM-5.4

## Summary

`ptr_iv_find_init` walks back from the preheader to index 0 looking for the def of the pointer vreg and stops only at an
instruction that is a jump target *strictly before* the preheader (`j < preheader_idx && q->is_jump_target`). When the
preheader instruction itself carries the label (an `if` without else directly in front of the loop), the walk goes
through the label and returns the def from the skipped arm. The exit value of the pointer is then substituted with
`skipped_init + step * trip_count`. Wrong code at -O1, -O2 and -Os; -O0 is right.

## Reproducer

`out/p1.c`, judged `hit` (`irexec: ssa:ptr_iv_exit_subst`):

```c
#include <stdio.h>
__attribute__((noinline)) int run(int c) {
  int m[2][8]; int i; int *V = m[0];
  if (c) { V = m[1]; }
  for (i = 0; i < 2; i++) { V++; m[0][i] = i; m[1][i] = i + 10; }
  return (int)(V - m[0]);
}
int main(void) { printf("%d\n", run(1)); printf("%d\n", run(0)); return 0; }
```

| clang -O0/-O1/-O2, gcc -O2, tcc -O0 | tcc -O1, -O2, -Os |
|---|---|
| `10` `2` | **`10` `10`** |

IR after `ssa:first_iter_exit` (before the pass), the pass turns `0022` into `Addr[StackLoc[-28]] SUB Addr[StackLoc[-68]]`:

```
0000: V1 <-- Addr[StackLoc[-68]] [ASSIGN]
0001: TEST_ZERO P0
0002: JMP to 4  if "=="
0003: V1 <-- Addr[StackLoc[-36]] [ASSIGN]     skipped when c == 0
0004: V0 <-- #0 [ASSIGN]                      preheader, jump target (label 4)
...
0022: T8 <-- V1 SUB Addr[StackLoc[-68]]
```

## Root cause

`source/opt/ssa/loop/ptr_iv_exit_subst.c`: `ptr_iv_find_init`, line 92 tests `j < preheader_idx && q->is_jump_target`,
so a label on the preheader itself is not a stop; lines 95-107 then accept the def found behind it (line 3 of the dump).

Missing condition: the def of the pointer vreg must lie in the preheader's own block, i.e. the walk must stop when the
preheader instruction is a jump target (and at every jump target behind it).

## Regression lock

None.

## Likely fix

In `ptr_iv_find_init`, start the walk with the same target test for `j == preheader_idx` (return 0 if
`compact_instructions[preheader_idx].is_jump_target`), or bound the scan by the start index of the preheader's block.

**Fix complexity:** S
