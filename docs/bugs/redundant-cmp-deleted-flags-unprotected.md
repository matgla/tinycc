# ra:redundant_cmp deletes a CMP and codegen then clobbers the surviving flags before their reader

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_redundant_cmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After a JUMPIF (and at a jump target) codegen sets `codegen_flags_live = 0`; only an emitted CMP sets it again.
When the pass deletes the CMP that followed, the instructions between it and the SELECT may use flag-setting
16-bit encodings, overwriting the flags the SELECT reads.

## Reproducer
out/h.c (fall-through edge); out/t1.c function f (taken edge); out/a1.c.

```c
#include <stdio.h>
__attribute__((noinline)) int f3(int a, int b, int c) { if (a == b) return 7; return a < b ? c + 1 : c; }
int main(void) {
  printf("%d\n", f3(1, 2, 10));
  printf("%d\n", f3(3, 2, 10));
  printf("%d\n", f3(2, 2, 10));
  return 0;
}
```

- hosts and tcc -O0: `11 10 7`
- tcc -O1, -O2, -Os: `10 10 7`
- tcc -O1 and -O2 with TCC_DISABLE_PASS=ra:redundant_cmp: `11 10 7` (right)

out/t1.c and out/a1.c are also right at -O2 with the pass off (verified 2026-12-08).

-O2 code: `cmp r0, r1; bne; ...; adds r0, r2, #1; it ge; movge r0, r2` (adds overwrites the flags).

## Root cause
Pass ra:redundant_cmp, tcc_ir_opt_redundant_cmp (source/opt/flat/dce/redundant_cmp.c:242 and :258), together
with the flag-liveness tracking in source/ir/codegen.c:5060 (reset at jump targets) and :7290-7294 (reset at
JUMPIF). Missing condition: codegen must treat the flags as live from the surviving CMP up to the reader of the
deleted one.

## Regression lock
none

## Likely fix
Have codegen set `codegen_flags_live` when a flag reader (SELECT/SETIF/JUMPIF) is still ahead, e.g. leave a
marker where the CMP was deleted, or compute liveness backwards from the readers (covering both edges). Simplest:
delete only a CMP whose next real instruction is a JUMPIF.

**Fix complexity:** S
