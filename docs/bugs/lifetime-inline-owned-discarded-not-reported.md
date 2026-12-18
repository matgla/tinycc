# `-Wlifetime` (`tcc_ir_lt_inline_result`): discarding an inlined `owned` return value is not reported at `-O2`/`-Os`

**Status:** open · **Severity:** correctness (missing diagnostic: level-dependent) · **Found:** 2026-12-16 (review of `tcc_ir_lt_inline_result`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Discarding the non-maybe `owned` return value of a function (`(void)make_owned();`) is an ownership leak error at `-O0` and `-O1`. When the callee is `static inline` and inlined at `-O2` and `-Os`, `tcc_ir_lt_inline_result` ignores `YASC_OWNED` return types without `YASC_MAYBE`, so the inlined result variable is never tracked as owned and the leak goes unreported.

## Reproducer
`out/l1b_inline_owned.c` (judge verdict `hit`):
```c
// diag: -Wlifetime
#pragma yasc
void free(drop int *?owned p);
int *?owned malloc(unsigned n);

static inline int *owned make_owned(void)
{
  int *?owned p = malloc(4);
  if (!p)
    for (;;) {}
  return p;
}

int f_drop_inline_owned(void);
__attribute__((noinline)) int f_drop_inline_owned(void)
{
  (void)make_owned(); // expect-error: an owned result is discarded
  return 0;
}

int main(void)
{
  return 0;
}
```
`armv8m-tcc -Wlifetime -c`:

| compiler / level | line 17 |
|---|---|
| tcc -O0, -O1 | `error: an owned result is discarded: it is never freed` |
| tcc -O2, -Os | nothing |

## Root cause
Pass: `inline-small-functions` triggers inlining at `-O2`/`-Os`; defect is in the raw-IR lifetime hook.
- `source/ir/lifetime.c:tcc_ir_lt_inline_result` (lines 370-377): only handles `(rq & YASC_MAYBE)` / non-view-non-owned (`LTV_MAYBE | LTV_RESULT`) and `YASC_VIEW` (`borrows`), returning early for `YASC_OWNED` without `YASC_MAYBE`. The caller's `inline_ret_vr` is a plain `VAR` with no `LTV_OWNED` tracking when discarded.

Missing condition: an inlined call returning an `owned` pointer must register `inline_ret_vr` (or emit an owned-result event) so discarding or not consuming it in the caller is diagnosed as for a non-inlined call.

## Regression lock
none

## Likely fix
In `tcc_ir_lt_inline_result`, when `rq & YASC_OWNED` (and not `YASC_UNCHECKED`), record `vreg` as an owned result (`LTV_OWNED | LTV_RESULT` + `LT_EV_RESULT` or `LTV_MAYBE` when `rq & YASC_MAYBE`) so `lt_check` reports if the caller discards it without moving/freeing it.

**Fix complexity:** S
