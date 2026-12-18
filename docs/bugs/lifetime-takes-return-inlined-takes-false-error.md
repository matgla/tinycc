# `-Wlifetime` (`lt_takes_return`): returning an inlined `takes(p)` call produces a false error at `-O1`+

**Status:** open · **Severity:** correctness (false positive error: valid code rejected at `-O1`+) · **Found:** 2026-12-16 (review of `lt_takes_return`) · **Reported by:** Antigravity, 2026-12-16

## Summary
A `takes(p)` function that forwards its parameter by returning the result of another `takes(p)` callee (`return inline_take(move(p));`) is valid at `-O0`. When `inline_take` is `static inline` and inlined at `-O1`, `-O2`, `-Os`, `p` is marked `LT_MOVED` into the inlined parameter and `inline_ret_vr` is not linked as a `takes(p)` forwarding call, so `lt_takes_return` emits a false error: `'wrap_inline' may return null but 'p' was moved: takes(p) leaves it to the caller`.

## Reproducer
`out/l2_takes_return.c` (judge verdict `hit`):
```c
// diag: -Wlifetime
#pragma yasc
void free(drop int *?owned p);
int *?owned malloc(unsigned n);
int *?@(owned, takes(p)) inner_take(int *owned p);
int *owned make_new(void);

static inline int *?@(owned, takes(p)) inline_take(int *owned p)
{
  int *?owned q = inner_take(move(p));
  return q;
}

int *?@(owned, takes(p)) wrap_inline(int *owned p);
__attribute__((noinline)) int *?@(owned, takes(p)) wrap_inline(int *owned p)
{
  return inline_take(move(p));
}
```
`armv8m-tcc -Wlifetime -c`:

| compiler / level | line 17 (`return inline_take(move(p));`) |
|---|---|
| tcc -O0 | nothing (accepted) |
| tcc -O1, -O2, -Os | `error: 'wrap_inline' may return null but 'p' was moved: takes(p) leaves it to the caller` |

## Root cause
Pass: `inline-small-functions` triggers inlining; defect is in the raw-IR lifetime analysis.
- `source/ir/lifetime.c:lt_takes_return` (lines 5658-5667): checks `(st & LT_MOVED) && (st & LT_OWN) && (rcall >= 0 || rvar >= 0) && ...` for a `takes(p)` call/result variable. When `inline_take` is inlined, `move(p)` moves `p` into the inlined parameter (`st == LT_MOVED`, not `LT_OWN | LT_MOVED`), and `tcc_ir_lt_inline_result` does not record the `takes(p)` relationship between the inlined parameter and `inline_ret_vr`.
- Consequently `(rs & LT_N_NULL) && (st & LT_MOVED)` fires `LT_TB_MAYBE`.

Missing condition: an inlined call to a `takes(p)` callee must bind its parameter/result with the same `takes(p)` forwarding link (leaving the caller's argument in `LT_OWN | LT_MOVED` linked to `inline_ret_vr`) as a non-inlined `FUNCCALLVAL`.

## Regression lock
none

## Likely fix
Record `takes(p)` metadata in `tcc_ir_lt_inline_param` / `tcc_ir_lt_inline_result` so binding an owned argument to an inlined `takes` parameter sets `LT_OWN | LT_MOVED` and `taken_by[v] = inline_ret_var` (or `take_call`), matching a non-inlined call.

**Fix complexity:** M
