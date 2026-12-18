# ra:redundant_cmp deletes the CMP at a label reached by a computed goto (`goto *p`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `rcmp_build_entry_map`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`rcmp_build_entry_map` (`source/opt/flat/dce/redundant_cmp.c:135-176`) tracks branch targets from `JUMP`/`JUMPIF` instructions and, when an `IJUMP` or `SWITCH_TABLE` is present (`indirect = 1`, lines 168-171), widens `entry` using `IRQuadCompact.is_jump_target`. Because backpatching never marks computed-goto (`goto *p`) target labels as `is_jump_target`, a `CMP` sitting at a computed-goto label on the fall-through edge of an earlier `CMP; JUMPIF` is not marked in `entry` and is deleted by `tcc_ir_opt_redundant_cmp`. Control arriving via `goto *p` then branches on stale flags from before the indirect jump.

## Reproducer

`out/p01_rcmp_cgoto.c` (judged `hit` by `DIR/judge`):

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int w) {
  void *arr[2] = { &&other, &&mid };
  if (w > 10) goto *arr[w & 1];
other:
  if (a < b) goto skip;
mid:
  if (a < b) return 2;
skip:
  return 3;
}
int main(void) {
  printf("%d %d %d\n", f(1, 2, 0), f(1, 2, 11), f(5, 2, 11));
  return 0;
}
```

Output at each level:
- clang, gcc, tcc -O0: `3 2 3`
- tcc -O1, -O2, -Os: `3 3 3`
- tcc -O2 with `TCC_DISABLE_PASS=ra:redundant_cmp`: `3 2 3`

IR of `f` after `ra:redundant_cmp` (`-O2`):
```
0000: CMP P2,#10
0001: JMP to 5  if "<=S"
0002: T0 <-- P2 AND #1
0003: T1 <-- GlobalSym(268435458) LOAD_INDEXED T0
0004: IJMP T1
0005: CMP P0,P1
0006: JMP to 11  if "<S"
0007: NOP                  <-- was CMP P0,P1 at mid:, deleted by ra:redundant_cmp
0008: JMP to 11  if ">=S"
0009: RETURNVALUE #2
0010: JMP to 12 
0011: RETURNVALUE #3
```

## Root cause

Pass: `ra:redundant_cmp` (`source/opt/flat/dce/redundant_cmp.c:183-266`).
Function: `rcmp_build_entry_map` in `source/opt/flat/dce/redundant_cmp.c:135-176` (lines 146-150 and 168-171), used by `tcc_ir_opt_redundant_cmp` (lines 204-209 and 249-261).

`rcmp_build_entry_map` relies on `is_jump_target` to identify indirect-jump targets when `IJUMP` is present, but computed-goto labels do not have `is_jump_target` set.

Missing condition: no computed-goto (`IJUMP`) target label may sit in `(i, j]` or `(j, m]` when dropping a `CMP` on the fall-through edge (either mark `ir->label_pos` targets after `tcc_ir_label_sync(ir)` or bail out when `IJUMP` is present).

## Regression lock

None.

## Likely fix

When an `IJUMP` is present in `rcmp_build_entry_map` (or `ir_opt_fn_features(ir) & IR_FN_IJUMP`), either bail out in `tcc_ir_opt_redundant_cmp` or call `tcc_ir_label_sync(ir)` and mark every resolved label index `ir->label_pos[IR_LABEL_WORDS * k + 1]` in `entry` (as `tcc_ir_opt_alloca_load_fwd` in `source/opt/flat/dce/dead_vla.c:476-522` does).

**Fix complexity:** S
