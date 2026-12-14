# -Wtainted-format misses a tainted format passed as the 8th or later parameter

**Status:** open · **Severity:** correctness (false negative of -Wtainted-format) · **Found:** 2026-12-03 (review of taint.c tf_encode) · **Reported by:** claude-sonnet-5-5

## Summary
A function whose 8th (or later) parameter reaches a printf format is never reported at its call, since summaries track only TM_NPARAM = 7 parameters.

## Reproducer
Program: out/s1.c (needs out/pre.h)

```
#include "pre.h"
int f(int a,int b,int c,int d,int e,int g,int h,char*s){ return printf(s); }
int main(void){ return f(1,2,3,4,5,6,7,getenv("X")); }
```

Command: `/home/mateusz/repos/yasos.zig/libs/tinycc/armv8m-tcc -ccompat -Wtainted-format -O0 -c out/s1.c -o /dev/null`

Output: no diagnostic (exit 0); out/s4.c with the pointer as 7th parameter (index 6) is reported

## Root cause
source/ir/taint.c: tf_encode/tf_vreg encode P7 as a slot, but the facts are uint8_t masks (TM_PARAM(j) = 1<<(j+1), TM_NPARAM 7, taint.c:72-73); the entry (lines 1748-1749) seeds only j < TM_NPARAM, sum_map/apply_sum (1530, 1542) skip j >= 7. The taint.c header (lines 26, 62-64) and docs/static_analysis_todo.md:364 mention the limit only for writes through parameters; the sink case is undocumented.

Missing condition: a parameter with index >= TM_NPARAM must either be tracked or make the check say so (no silent dropping)

## Regression lock
none

## Likely fix
widen the masks to uint16_t/uint32_t (TM_NPARAM 15 or 31) or treat an out-of-range parameter as 'any' (TM_SRC-like pessimistic bit) and document it

**Fix complexity:** M
