# -Wlifetime: a result that `borrows(a, b)` from two different owned arguments is not followed, a use after free is silent

**Status:** closed (fixed in `source/ir/lifetime.c`: added `call_bset`/`call_bcnt` to record all owned arguments passed to `borrows(...)` parameters, and propagate multi-owner sets from both calls and inlined `lt_pres` into `vbset`/`vbrow`) · **Severity:** correctness (missing diagnostic, use after free accepted) · **Found:** 2026-12-10 (Sonnet review of `tcc_ir_lt_inline_result`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A call whose result is declared `borrows(a, b)` makes the result live only as long as both `a` and `b`
(docs/static_analysis_todo.md: "points into x, lives as long as x, dead when x is freed"). When two different owned
variables are passed for `a` and `b`, the result is tied to neither of them: `q = both(o, p, w); free(p); *q` is not
reported at any level. Passing the same owner twice (`both(p, p, w)`) or a single `borrows(b)` is reported.

## Reproducer
`out/a3.c` (judge verdict `o0`)
```c
#pragma yasc
// diag: -Wlifetime
// expect: 0
void *owned malloc(unsigned n);
void free(drop void *?owned p);
int printf(char *f, ...);

static char *borrows(a, b) both(char *a, char *b, int w)
{
  if (w)
    return a;
  return b;
}

__attribute__((noinline)) static int f1(int w)
{
  char *owned p = malloc(4);
  char *owned o = malloc(4);
  *p = 1;
  *o = 2;
  char *q = both(o, p, w);
  free(p);
  int r = *q; // expect-error: freed
  free(o);
  return r;
}
int main(void)
{
  @discard(printf("0\n"));
  return f1(0);
}
```
| | diagnostics (`armv8m-tcc -Wlifetime -c`) |
|---|---|
| expected | line 23: 'q' is used after 'p', which it borrows from, was freed |
| tcc -O0, -O1, -O2, -Os | **none** |
| control `both(p, p, w)`, -O0 | line 23: 'q' is used after 'p', which it borrows from, was freed; note line 22 |

Control at every level: `borrows(b) second(char *a, char *b)` called as `second(o, p)` (out/a4.c f1) is reported.

## Root cause
Pass: none (IR lifetime check). source/ir/lifetime.c:
- not inlined (-O0): lt_instr, line 4426:
  `c->call_bsrc[call_id] = c->call_bsrc[call_id] == -1 || c->call_bsrc[call_id] == o ? o : -2;` records "several owners"
  as -2; the readers take only `>= 0` (line 3462 `c->call_bsrc[bc] >= 0`; lt_call_result_owner line 3438 passes the -2
  on), so the result borrows from nothing.
- inlined (-O1 up): lt_pres_owner, line 3420 `return -1; /* several: as a call's, not followed */`.
Missing condition: a call result that borrows from several owned variables must borrow from all of them (an owner set,
as `vbset` gives a copy of `c ? a : b`), not from none. (Read from the source; the same-owner control shows the
single-owner path works. Not confirmed by a patched build.)

## Regression lock
none

## Likely fix
Record the owners of a call's result as a set (per-call bitmask / small list, LT_MAX_BOWN like the copy path) in
lt_instr and lt_pres_owner, and give the result variable all of them the way a copy of a pointer with several owners
gets them (lifetime.c ~5218-5231). Related, different cause: docs/bugs/borrow-chain-call.md (an argument that is itself a
borrow records no owner).

**Fix complexity:** M
