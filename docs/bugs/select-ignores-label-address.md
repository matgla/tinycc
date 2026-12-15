# The select pass takes an arm away although `goto *p` enters it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_jumpif_invert`) · **Reported by:** claude-sonnet-5-5 (program), claude-opus-5-5 (cause)

## Summary
An arm of an `if` holds a label whose address is taken. The pass rewrites the arm and the indirect jump lands elsewhere. Wrong code at -O0
(first program) and at -O1, -O2, -Os (second).

## Reproducer
```c
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int g(int a, int b, int sel){
  static void *tab[1] = {&&B};
  int r = 0;
  if (sel) goto *tab[0];
  r = 3;
  if (a < b) { B: goto D; }
  r += 10;
  sink = r;
  D: r += 1000;
  return r;
}
int main(void){
 for(int a=0;a<3;a++)for(int b=0;b<3;b++)for(int s=0;s<2;s++) printf("%d ",g(a,b,s));
 puts("");return 0;}
```

Host: `1013 1000 1003 1000 ...`; tcc -O0: `1013 1010 1003 1010 ...`.

```c
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int g(int a, int b, int sel){
  static void *tab[2] = {&&B, &&C};
  int r = 0;
  if (sel) goto *tab[sel-1];
  r = 3;
  if (a < b) goto C;
  B: goto D;
  C: r += 10;
  sink = r;
  D: r += 1000;
  return r;
}
int main(void){
 for(int a=0;a<3;a++)for(int b=0;b<3;b++)for(int s=0;s<3;s++) printf("%d ",g(a,b,s));
 puts("");return 0;}
```

Host and tcc -O0: `1003 1000 1010 ...`; tcc -O1, -O2, -Os: `1003 1010 1010 ...`. Both are right with `TCC_DISABLE_PASS=select`.

## Root cause
`source/opt/flat/cfg/if_convert.c`, `tcc_ir_opt_select`. `jt_cnt` counts JUMP, JUMPIF and SWITCH_TABLE edges. A label reached by IJUMP is in none of them.
The line that rewrites these two shapes was not traced.

Missing condition: **no label whose address is taken lies in the rewritten arms**.

## Regression lock
None.

## Likely fix
Not tried. Count the labels of `label_pos` whose address is taken in `jt_cnt`, or return 0 for a function with an IJUMP. `asm goto` labels need the
same look. Same class: `jumpif-invert-ignores-label-address.md`.

Note that checking `IR_FN_IJUMP` alone would miss the `asm goto` case below, because `asm goto` targets live in `INLINE_ASM` label lists without `IJUMP`.

**Fix complexity:** S

**Related:** `tcc_ir_opt_post_ra_forward_diamond` (if_convert.c) has the same gap, hidden today by this bug: fix both together (its review card, Open).

## Second way: `asm goto` label on the branch arm
An `asm goto` target label placed on an `if` arm (such as `{ L1: goto L2; }`) is likewise omitted from `jt_cnt` (`tcc_ir_opt_select` only counts `JUMP`, `JUMPIF`, and `SWITCH_TABLE` targets), so `select` rewrites `0004: JMP to 6 if "=="; 0005: JMP to 7` into `0004: JMP to 7 if "!="; 0005: NOP` at `-O0`, `-O1`, `-O2`, `-Os` (before `select`, `L1` points to `0005: JMP to 7`). After NOP compaction, label `L1` lands on `P2 <-- #10 [STORE]` (`res = 10`).

Reproducer (`/tmp/tinycc-review/jumpif_invert/asm_goto_1.c`, verified 2026-12-14 against `gcc -O2` and via `-dump-ir-passes=all` + `arm-none-eabi-objdump -d`):
```c
#include <stdio.h>
#ifdef __arm__
#define J "b %l0"
#else
#define J "jmp %l0"
#endif
__attribute__((noinline)) int f(int x, int k, int res) {
    if (k) asm goto(J : : : : L1);
    if (x) {
L1:
        goto L2;
    }
    res = 10;
L2:
    return res;
}
int main(void) {
    printf("%d\n", f(0, 1, 99));
    return 0;
}
```
- `gcc -O2`: prints `99`.
- `armv8m-tcc -O0`, `-O1`, `-O2`, `-Os` (QEMU `mps2-an505`): all print `10`. In `ZZ2_sel`, `0005: JMP to 7` becomes `0005: NOP`; in the object file (`-O0` and `-O2`), `f`'s `b.w L1` (`0xe`) jumps to symbol `L1` (`0x19` at `-O0`, `0x15` at `-O2`, i.e. Thumb address `0x18`/`0x14`), which is `movs r5, #10` (`250a`, the `res = 10` store) instead of `L2`.
- With `TCC_DISABLE_PASS=select`, QEMU `mps2-an505` prints `99` at `-O0` (matching host), while `-O2` still prints `10` because `tcc_ir_opt_jumpif_invert(ir, 0)` (called ungated inside `ra_cfg_cleanup` at `source/ir/regalloc_entry.c:736`) deletes the same `0005: JMP to 7` right before `dse` (`jumpif-invert-ignores-label-address.md`).
