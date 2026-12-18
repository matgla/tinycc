# `-Wlifetime` (`un_agg_check`): `&s` of an `= undefined` aggregate passed to an inlined `in`/`inout` parameter is not reported at `-O1`+

**Status:** open · **Severity:** correctness (missing diagnostic: level-dependent) · **Found:** 2026-12-16 (review of `un_agg_check`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Passing the address of an uninitialized `= undefined` struct or array (`struct S s = undefined; rd_agg(&s);`) to a parameter that may read it is an error at `-O0`. When the callee is `static inline` and inlined at `-O1`, `-O2`, `-Os`, `ua_block` only checks `FUNCPARAMVAL` (`un_param_kind == 2`) and treats the binding `ASSIGN param, t` as an untracked address escape (`ua_set`), silently accepting the uninitialized read.

## Reproducer
`out/l4b_agg_more.c` (judge verdict `hit`):
```c
// diag: -Wlifetime
#pragma yasc
struct S { int x; int y; };

static inline int rd_agg(struct S *p)
{
  return p->x;
}

int f_agg_inline_in(void);
__attribute__((noinline)) int f_agg_inline_in(void)
{
  struct S s = undefined;
  return rd_agg(&s); // expect-error: has no value yet
}

int main(void)
{
  return 0;
}
```
`armv8m-tcc -Wlifetime -c`:

| compiler / level | line 14 (`rd_agg(&s)`) |
|---|---|
| tcc -O0 | `error: 's' has no value yet where it goes to parameter 1 of 'rd_agg', which may read it: write it first, or the parameter should say 'out'` |
| tcc -O1, -O2, -Os | nothing |

## Root cause
Pass: `inline-small-functions` triggers inlining; defect is in the raw-IR aggregate check.
- `source/ir/lifetime.c:ua_block` (lines 8109-8126): checks `un_param_kind == 2` only on `TCCIR_OP_FUNCPARAMVAL`. When `rd_agg` is inlined, the call becomes `ASSIGN param, t`, which hits line 8124 (`else if ((a = ua_addr(c, q, src[k])) >= 0) ua_set(c, a);`) and marks `s` set without warning.
- Related to `docs/bugs/yasc-undefined-address-to-inlined-in-param-not-reported.md` (which covers `un_check` / `un_addr_insn` for scalars); `un_agg_check` / `ua_block` is a separate pass and does not inspect `un_outparam` either.

Missing condition: binding `&agg` of an `= undefined` aggregate to an inlined callee's `in`/`inout` parameter must report `un_report_param` (and `out`/`?out` bindings must be distinguished from general address escapes) just like `FUNCPARAMVAL`.

## Regression lock
none

## Likely fix
Record inlined yasc parameter kinds (`in`/`inout`/`out`/`?out`, callee symbol, arg index) on `TCCIRState` (shared with `un_check`), and check them in `ua_block` on `ASSIGN`/`STORE` to an inlined parameter variable.

**Fix complexity:** M
