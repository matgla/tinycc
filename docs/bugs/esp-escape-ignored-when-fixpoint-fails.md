# entry_store_prop drops every escape when its vreg address map does not converge in 64 rounds

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `esp_build_map`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`esp_build_map` gives up after 64 rounds and returns 0. `esp_for_each_escape` then reports no escape and returns 0
("caller must assume everything escapes"). The caller, `tcc_ir_opt_entry_store_prop`, sets `all = 1` for that case
but only acts on it `if (all && esc.count + esc.many > 0)`; with a failed map both counts are 0, so nothing is
invalidated. Entry stores of an object whose address escaped through a long vreg copy chain are then forwarded
past the call that writes the object.

## Reproducer
out/chain.c: 90 pointer locals copied in a loop in the order `p0 = p1; p1 = p2; ... p88 = p89; p89 = &a[1];`, so
the address needs one round per link to reach p0:
```c
#include <stdio.h>
__attribute__((noinline)) void wr(int *p, int a, int b){ p[-1]=a; p[1]=b; }
__attribute__((noinline)) int f(int n){
  int a[4]={1,2,3,4};
  int *p0 = 0, *p1 = 0, /* ... */ *p89 = 0;
  for (int k=0;k<n;k++){
    p0 = p1;
    p1 = p2;
    /* ... */
    p88 = p89;
    p89 = &a[1];
  }
  wr(p0, 99, 77);        /* a[0] = 99, a[2] = 77 */
  return a[0]+a[2];
}
int main(void){ printf("%d\n", f(95)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `176` |
| tcc -O0 | `176` |
| tcc -O1, -O2, -Os | `4` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=entry_store` | `176` |

The judge's verdict is `hit` (irexec names `entry_store`). The same program generated with N pointers at -O1:
N = 40 and 60 print 176, N = 64, 66, 70 print 4 -- the break at the 64-round limit. out/chain_short.c (10 pointers)
is `same`.

## Root cause
Pass: entry_store (`TCC_DISABLE_PASS=entry_store` fixes it).
- source/opt/flat/memory/entry_store_prop.c:205-232 (`esp_build_map`): `while (changed && rounds++ < 64)`, returns
  `!changed`.
- entry_store_prop.c:247-249 (`esp_for_each_escape`): with ok == 0 the loop `for (...; ok && i < n; ...)` reports
  nothing; returns 0.
- entry_store_prop.c:758 (`tcc_ir_opt_entry_store_prop`): `all = !esp_for_each_escape(...) || esc.many` is 1, but
  779 `if (all && esc.count + esc.many > 0)` needs a collected escape, so the failed map invalidates nothing. The
  phase-1 "address taken" loop (740-750) kills only the entry store at a[1]'s own offset, not a[0] and a[2].
Missing condition: when `esp_for_each_escape` returns 0 the pass invalidates every non-read-only entry store,
whether or not an escape was collected.

## Regression lock
none

## Likely fix
Keep the return of `esp_for_each_escape` in a variable and test `if (all && (!ok || esc.count + esc.many > 0))`, or
have `esp_for_each_escape` call `fn` once with an ESP_MANY address when the map failed. Also check the other
`esp_build_map` caller (line 1102, `pm_ok`) honours a 0.

**Fix complexity:** S
