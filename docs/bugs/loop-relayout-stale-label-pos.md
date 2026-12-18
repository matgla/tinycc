# `loop_relayout` drops/misplaces labels anchored on the elided body-to-latch jump, misdirecting `asm goto` out of the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `relayout_map`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`try_relayout_loop` / `relayout_retarget` permutes `[region_start, region_end]` in place and remaps `JUMP`, `JUMPIF`, and `SWITCH_TABLE` targets via `relayout_map`, but never updates `ir->label_pos` for labels anchored on instructions that `try_relayout_loop` deletes (such as `body_end_jmp`, the body's closing `JUMP -> latch_start`). Because `body_end_jmp` becomes a dead `NOP` past `new_backedge` (keeping its `orig_index`), `label_resolve` still resolves the label to `region_end` outside the loop, so an `asm goto` to a label at the end of a loop body jumps past the back-edge and exits the loop early at `-O1`, `-O2`, and `-Os`.

## Reproducer

`out/p20_relayout_end_label.c` (minimal function `test_relayout_end_label`):

```c
// expect: 206 324 100
#include <stdio.h>

__attribute__((noinline))
int side_call(int x) { return x + 1; }

__attribute__((noinline))
int test_relayout_end_label(int n) {
    int sum = 0;
    for (int i = 0; i < n; i++) {
        sum += side_call(i);
        if (i == 1) {
            __asm__ goto("b %l0" : : : : end_of_body);
        }
        sum += 100;
end_of_body:
        ;
    }
    return sum;
}
```

Output on `out/p20_relayout_end_label.c`:
- Expected / tcc `-O0`: `206 324 100`
- tcc `-O1`, `-O2`, `-Os`: **`103 324 100`**
- tcc `-O1`/`-O2` with `TCC_DISABLE_PASS=loop_relayout`: `206 324 100`

IR before and after `ssa:loop_rotate` (`try_relayout_loop`) at `-O1`:
```
Before:
0013: VReg? <-- #0            (INLINE_ASM b %l0 -> end_of_body)
0014: V0 <-- V0 ADD #100
0015: JMP to 5                (body_end_jmp, anchor of end_of_body:)
0016: T2 <-- V0 [LOAD]

After:
0011: T0 <-- V1 [ASSIGN]      (new_latch_start)
0012: V1 <-- T0 ADD #1
0013: JMP to 2                (new_backedge)
0014: NOP
0015: NOP                     (still holds body_end_jmp's orig_index!)
0016: T2 <-- V0 [LOAD]
```
`end_of_body:` resolves to index 15 (past `new_backedge`), so `b %l0` breaks out of the loop on `i == 1`, returning `103` instead of `206`.

## Root cause

`source/opt/flat/loop/loop_relayout.c`: `relayout_retarget` (lines 96-145) remaps `JUMP`/`JUMPIF` and `SWITCH_TABLE` targets via `relayout_map`, and `try_relayout_loop` (lines 279-284) only rejects `IJUMP` inside `[region_start, region_end]`. Neither updates `ir->label_pos` via `relayout_map` (nor clears stale `orig_index` on the zeroed/NOPed `tramp_idx` and `body_end_jmp` slots and updates `l[1]`/`l[2]` like `tcc_ir_frame_scope_remap` / `switch_head.c:166`), and `tcc_ir_cfg_loop_has_label_block` ignores `asm goto` labels.

Missing condition: **Every `ir->label_pos` anchor inside `[region_start, region_end]` (including `asm goto` and `goto *p` labels on elided jumps or NOP gaps) must be remapped with `relayout_map` and re-anchored to the new instruction's `orig_index` (or a loop containing a label inside the region must be declined).**

## Regression lock

None.

## Likely fix

In `relayout_retarget` (`source/opt/flat/loop/loop_relayout.c`), before `loop_relayout` permutes the region, call `tcc_ir_label_sync(ir)`, and after writing the new buffer (with `orig_index = 0` on the cleared `NOP` slots), remap each `ir->label_pos` index inside `[region_start, region_end]` via `relayout_map(m, p)` and update `l[2] = ir->compact_instructions[np].orig_index` (and set `is_jump_target = 1` at `np`). Also consider rejecting external `IJUMP`/`asm goto` entries in `try_relayout_loop` if `tcc_ir_cfg_loop_has_label_block` only covers `IJUMP`.

**Fix complexity:** S
