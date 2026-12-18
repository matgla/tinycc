# `-Wlifetime` (`tcc_ir_lt_inline_result`): inlined call borrowing from 5+ parameters drops borrow tracking at `-O1`+

**Status:** open · **Severity:** correctness (missing diagnostic: level-dependent) · **Found:** 2026-12-16 (review of `tcc_ir_lt_inline_result`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a `static inline` function's view return type specifies `borrows(...)` with 5 or more parameters (even if only 1 of the arguments is owned and the rest are non-owning views), `tcc_ir_lt_inline_result` hits `if (n == 4) { n = -1; break; }` and sets `r[1] = -1`. At `-O1`/`-O2`/`-Os`, `lt_pres_owner` then returns `-1`, silently dropping borrow tracking and accepting a use-after-free that `-O0` rejects.

## Reproducer
`out/l1a_inline_borrow5.c` (judge verdict `hit`):
```c
// diag: -Wlifetime
#pragma yasc
void free(drop int *?owned p);
int *?owned malloc(unsigned n);

static inline int *?borrows(a) pick_maybe(int *a)
{
  return a;
}

static inline int *borrows(a, b, c, d, e) borrow5(int *a, int *b, int *c, int *d, int *e)
{
  (void)b;
  (void)c;
  (void)d;
  (void)e;
  return a;
}

int f_inline_maybe_and_borrow(int *owned x);
__attribute__((noinline)) int f_inline_maybe_and_borrow(int *owned x)
{
  int *?v = pick_maybe(x);
  int r = *v; // expect-error: may be null
  free(x);
  return r + *v; // expect-error: freed
}

int f_inline_borrow5(int *owned a, int *b, int *c, int *d, int *e);
__attribute__((noinline)) int f_inline_borrow5(int *owned a, int *b, int *c, int *d, int *e)
{
  int *v = borrow5(a, b, c, d, e);
  free(a);
  return *v; // expect-error: freed
}

int main(void)
{
  return 0;
}
```
`armv8m-tcc -Wlifetime -c`:

| compiler / level | line 34 (`*v` after `free(a)`) |
|---|---|
| tcc -O0 | `error: 'v' is used after 'a', which it borrows from, was freed` |
| tcc -O1, -O2, -Os | nothing |

## Root cause
Pass: `inline-small-functions` triggers inlining; defect is in the raw-IR lifetime hook.
- `source/ir/lifetime.c:tcc_ir_lt_inline_result` (lines 380-393): `lt_pres` stores only 4 parameter indices (`r[2..5]`) and breaks with `n = -1` when a 5th borrowed parameter is encountered.
- `source/ir/lifetime.c:lt_pres_owner` (line 3424): `return r[1] < 0 ? -1 : o;` treats `-1` as "no owner".

Missing condition: `tcc_ir_lt_inline_result` must either store all borrowed parameter indices (up to `YASC_BORROWS_MAX_PARAMS`, or a bitmask in `lt_pres`) or preserve the borrowed owners instead of discarding them past 4 parameters.

## Regression lock
none

## Likely fix
Store a `uint32_t` parameter-index bitmask or expand `lt_pres` entries so all borrowed parameters of an inlined call are recorded without dropping past 4.

**Fix complexity:** S
