# A written 64-bit parameter is moved into r0:r1 before the earlier parameter in r0 is last read

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of tcc_ir_opt_add_deref_fold, judge "hit") · **Reported by:** claude-sonnet-5-5

## Summary
`s += *(unsigned short *)...; return s;` with `s` a 64-bit parameter (r2:r3) and the pointer in r0: at -O1/-O2/-Os the
prologue copies `s` into r0:r1 first, then reads the pointer from r0, which now holds the low word of `s`. The pointer
parameter's last read comes after the copy. -O0 is right. It is not the fold: the address `p + 6000` is above the
displacement range, so `tcc_ir_opt_add_deref_fold` never touches it (its lines 188-247 do not run), and the code is wrong
the same with `-fno-disp-fusion`. The IR after every pass up to `ra:redundant_cmp` is right (judge: "irexec": "regalloc").

## Reproducer
`~/.cache/tinycc-review/batch3/tcc_ir_opt_add_deref_fold/out/zext64_param_clobber.c`

```c
__attribute__((noinline)) unsigned long long f(const unsigned short *p, unsigned long long s)
{
  s += p[3000];
  return s;
}
/* main: static unsigned short a[3001]; a[3000] = 60000; printf("%llu\n", f(a, 10)); */
```
hosts and -O0: `60010`; -O1, -O2, -Os: `63497`.

-O1 code (armv8m-tcc -ccompat -O1 -fno-pic -mno-sb-relative-got) for the sibling `s += p[3000]` on `long long`:
```
mov r0, r2        ; s low into r0 -- p was in r0
mov r1, r3
movw r3, #6000
adds r2, r0, r3   ; address built from the clobbered r0
ldrh r3, [r2]
adds r0, r0, r3
adc.w r1, r1, #0
```
Variants: `p[2]` on `unsigned short`, `unsigned char`, `short` with `long long s` all fail (4106, 26, 4106 instead of
60010, 260, -290); the same with `int *p` and `long long s` is right, and `return s + p[3000];` (s not written) is right.
So it needs a widening of a narrow load (zero-extension to `adc #0`), and a parameter that is written (`P1 <-- T3 [STORE]`).

## Root cause
Register allocation / parameter home assignment (not located further): the written parameter P1 (r2:r3) gets its home
in r0:r1, the return pair, with the copy emitted at function entry, although P0 (r0) is still live until the first
instruction.

## Regression lock
none

## Likely fix
Treat the interval of a parameter that is written as starting at entry, so it conflicts with every parameter whose last
use is later; or emit the entry copies after the last read of the registers they overwrite.

**Fix complexity:** M
