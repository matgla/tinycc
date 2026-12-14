# ra:redundant_cmp deletes the CMP at a label reached by asm goto

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_redundant_cmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The pass's entry map counts JUMP/JUMPIF targets (and is_jump_target only under IJUMP/SWITCH_TABLE). An
`asm goto` edge is neither, so a compare at its target label is deleted and the asm path branches on stale flags.

## Reproducer
out/g3.c (fall-through edge), out/g4.c (taken edge: replace `return 1;` after the first `if` by
`if (a < b) goto mid; return 1;`).

```c
#include <stdio.h>
#ifdef __arm__
#define J "b %l[mid]"
#else
#define J "jmp %l[mid]"
#endif
__attribute__((noinline)) int f(int a, int b, int w) {
  if (w) { asm goto(J :::: mid); }
  if (a < b) return 1;
mid:
  if (a < b) return 2;
  return 3;
}
int main(void) {
  printf("%d\n", f(1, 2, 1));
  printf("%d\n", f(5, 2, 1));
  return 0;
}
```

- hosts (x86 `jmp`) and tcc -O0: `2 3`
- tcc -O1, -O2, -Os: `3 3`
- tcc -O1 and -O2 with TCC_DISABLE_PASS=ra:redundant_cmp: `2 3` (right; out/g2.c too)

-O2 code: the instruction at `mid` is a `bge` with no `cmp` before it on the asm path.

## Root cause
Pass ra:redundant_cmp, rcmp_build_entry_map (source/opt/flat/dce/redundant_cmp.c:143-171), used by
tcc_ir_opt_redundant_cmp lines 227-238 and 252-254. Missing condition: no asm goto may enter between the
surviving compare and the deleted one.

## Regression lock
none

## Likely fix
Return 0 from tcc_ir_opt_redundant_cmp when `ir->func_has_asm_goto` (as source/opt/flat/dce/dce.c:67 tests it).

**Fix complexity:** S
