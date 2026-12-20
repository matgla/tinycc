# A value the fall-through path computes before an address-taken label is computed after the label

**Status:** partially done · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (local review pipeline, review of `gdcse_apply`) · **Reported by:** qwen4-35b-a3b (program), qwen3.8-flash-next (analysis), claude-opus-5-5 (reduction, cause) · **Fixed (partially):** 2026-12-20 (parameter version; the static-global variant is split into [cgoto-const-global-carries-value-over-skip-label](cgoto-const-global-carries-value-over-skip-label.md))

## Summary
`a = 0; if (x) goto *&&skip; a = g + 1; skip: return a + (g & 0xff);`. At -O1, -O2 and -Os the instruction that makes
`a = g + 1` lands after the label `skip`. The path that comes in by `goto *` runs it too, so it returns `g + 1 + 52`
instead of `52`. No `TCC_DISABLE_PASS` name changes it: with all 187 names off at once -O1 is still wrong. tcc -O0 is
right.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x, int g)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}
int main(void) { printf("%d %d\n", f(0, 0x1234), f(1, 0x1234)); return 0; }
```
gcc, clang (ASan, UBSan), tcc -O0: `4713 52`. tcc -O1, -O2, -Os: `4713 4713` (judge: hit; irexec cannot run the function,
IJUMP is unsupported).

`f` at -O1 (`arm-none-eabi-objdump -D -b binary -M force-thumb` of `.text`; `skip` = 0x13, the Thumb address of 0x12):
```
   2:  movs  r2, #0          a = 0
   4:  ldr.w r3, [r9]        &&skip  (R_ARM_THM_BF18 skip)
   a:  cbz   r0, 0x12
   c:  ldr r3, [sp]; mov ip, r3; bx ip     goto *targets[1]
  12:  uxtb  r0, r1          skip: b = g & 0xff
  14:  adds  r2, r1, #1      a = g + 1   <- after the label: the goto path runs it
  16:  adds  r0, r2, r0
```
At -O0 `first` and `skip` are at different addresses and the code is right. The reviewed program had `g` as a static
global that is never written: at -O1 the whole function folds to `movw r0, #4713` and `first` and `skip` get the same
address. That looks like the same bug but is a different mechanism (`ssa:const_prop_tmp` carrying a folded
constant over the label), split into
[cgoto-const-global-carries-value-over-skip-label](cgoto-const-global-carries-value-over-skip-label.md).

Found by the review of `gdcse_apply` (source/opt/flat/memory/global_deref_cse.c), but not caused by it:
`TCC_DISABLE_PASS=global_deref_cse` (also with `ra:`, `ssa:`, `flat:`) leaves the output wrong. It is not
[gdcse-computed-goto-label](gdcse-computed-goto-label.md), and not
[codegen-drops-reload-at-address-taken-label](codegen-drops-reload-at-address-taken-label.md) (that is an -O0 reload
left out; here nothing is reloaded, the add is put on the wrong side of the label).

## Root cause
Established 2026-12-20: `ra_bump_sink` (`source/ir/regalloc_entry.c`, pass `ra:bump_sink`) sank
`V0 <- P1 ADD #1` past `V1 <- P1 AND #255`, the first instruction of the address-taken `skip:` label.
Its jump-target guard uses `is_jump_target`, which backpatching never sets for address-taken labels (they
follow their anchor by `orig_index`, not by position), so the sink treated the label as ordinary code.
Confirmed by `-dump-ir-passes=all` diffing and by `TCC_DISABLE_PASS='ra:bump_sink'` making the reproducer
pass. Not phi elimination and not `gdcse_apply`.

## Regression lock
`tests/ir_tests/1071_cgoto_fallthrough_value.c` (parameter version, plus SUB and at-label variants).

## Fix (partially done)
`ra_bump_sink` now syncs `label_pos` and, in functions with an address-taken (`&&label`) or asm-goto label,
builds an `is_label` bitmap: a candidate standing at a label is not sunk, and the scan stops at a label
position. The ASSIGN copy-forwarding phase is unchanged (it is safe across a label: `P` is not written
until the final bump). Code size is byte-identical to base at -O1, -O2 and -Os (`bench/optdiff.py`).

Remaining: the reviewed program's static-global form (`g` a never-written static) still folds to a
constant on both paths, through `ssa:const_prop_tmp` carrying the folded value over the label — a different
mechanism, split into
[cgoto-const-global-carries-value-over-skip-label](cgoto-const-global-carries-value-over-skip-label.md),
locked by the xfail test `tests/ir_tests/1072_cgoto_const_global_skip.c`.

**Fix complexity:** M
