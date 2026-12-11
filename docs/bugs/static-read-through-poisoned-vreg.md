# tu_no_readers: a read through a pointer vreg with two different definitions is no read of the static, its stores are removed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of tcc_ir_collect_tu_func_summary) · **Reported by:** claude-sonnet-5-5

## Summary
`tu_vreg_map_def` poisons a vreg that has two definitions deriving different statics (or one deriving a static and
one deriving nothing): the entry becomes NULL, and `tu_vreg_map_lookup` answers "no static". Every consumer reads NULL as
"not a static address", so a load through that pointer is not a read of any static. The statics stay in `addr_only_syms`
and never reach `escaped_syms`, so they are no reads either. A static that is only read this way gets
`tu_no_readers`, and `dead_static_store` deletes every store to it: the program reads the initial value.
The same poison logic is in `tcc_ir_collect_tu_static_reads_preopt` (same file), so the pre-opt net does not catch it.

## Reproducer
`~/.cache/tinycc-review/batch2/tcc_ir_collect_tu_func_summary/out/a2.c` (variant `b3.c`), judged "hit":
```c
#include <stdio.h>
static int g;
__attribute__((noinline)) void set(int v) { g = v; }
__attribute__((noinline)) int get(int *q, int c) { int *p = &g; if (c) p = q; return *p; }
int main(void) { int z = 7; set(3); printf("%d\n", get(&z, 0)); printf("%d\n", get(&z, 1)); return 0; }
```
Hosts and tcc -O0: `3` `7`. tcc -O1, -O2, -Os: `0` `7`. `TCC_DISABLE_PASS=dead_static_store` gives `same`.
b3.c (`p = &g; if (c==1) p = &h; if (c==2) p = q;`): want `3 103 9`, got `0 103 9` at -O1/-O2/-Os.

## Root cause
source/opt/flat/ipa/tu_func_summary.c: `tu_vreg_map_def` (l.136-157) sets the entry to NULL on a second, different definition;
`tcc_ir_collect_tu_func_summary` phase 1/2 (l.478-592, 800-822) and `tcc_ir_collect_tu_static_reads_preopt` (l.~225-300) take
NULL as "derives nothing". Missing condition: a poisoned vreg must mean "may hold the address of any static it was derived
from", not "holds none".

## Regression lock
none.

## Likely fix
Keep the set of statics a vreg was derived from (or a poisoned-but-tainted flag with the first sym kept in a separate set), and
treat a load/deref/escape through such a vreg as a read/escape of all of them; or on poison add the sym to `escaped_syms`
(and to `tu_source_reads` in the pre-opt walk) immediately.

**Fix complexity:** M

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
