# -Wlifetime view escape: past 30 owned variables, 27 parameters, 16 member entries or 8 copy rounds the check stops silently

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Four fixed limits of the view escape check drop what does not fit. `c.overflow` (the "split it" warning) exists for two
other tables and is set by none of these. Same family as lifetime-selfp-cap-32-silent.md,
lifetime-owned-member-slots-cap-64.md and lifetime-global-temp-cap-silent.md (other tables).

## Reproducer
All `tcc -Wlifetime -c`, all judge `o0`.

1. Copy rounds, `out/r/rounds.c` (the control with three variables, `out/c2.c`, is reported, judge `same`):
```c
// diag: -Wlifetime
#pragma yasc
const char *?g;
void f(char *p, int n);
void f(char *p, int n)
{
  const char *?a = nullptr;
  const char *?b = nullptr;
  const char *?c = nullptr;
  const char *?d = nullptr;
  const char *?e = nullptr;
  const char *?h = nullptr;
  const char *?i = nullptr;
  const char *?j = nullptr;
  const char *?k = nullptr;
  const char *?l = nullptr;
  while (n--)
  {
    g = l; // expect-error: 'p' is a view
    l = k;
    k = j;
    j = i;
    i = h;
    h = e;
    e = d;
    d = c;
    c = b;
    b = a;
    a = p;
  }
}
int main(void)
{
  return 0;
}
```
2. Owned variables, `out/r/owncap.c`: 31 locals `void *?owned a0 = mk();` ... `a30`, then `g = a30;`, then `rel(a0); ...
   rel(a30);`. Expected at `g = a30`: "a view of 'a30' is stored in global 'g', which outlives it".
   Control `out/r/owncap_ctl.c`, the same with `g = a29;`.
3. Parameters, `out/r/parcap.c`: `void f(char *p0, ..., char *p27) { g = p27; }`. Control `g = p26;` (`out/i2.c`).
4. Member entries, `out/r/entcap.c`: structs `struct Si { char *owned buf; char *borrows(buf) p; };` S0 to S16, one
   parameter of each; `take(s1->p); ... take(s16->p); rel(move(s0->buf));`, then `s0->buf` is set again. Expected at the
   `rel`: "'s0->p' borrows from 's0->buf', which is freed or changed here". Control `out/r/entcap_ctl.c` with S0 to S8.

| | rounds | owned | parameters | entries |
|---|---|---|---|---|
| expected | error | error | error | error |
| tcc -O0, -O1, -O2, -Os | **nothing** | **nothing** | **nothing** | **nothing** |
| control, one less / fewer | error | error | error | error |

## Root cause
Pass: none (the IR lifetime check). source/ir/lifetime.c, `tcc_ir_view_escape_check`:
- line 10562, `for (...; grew && round < 8; ...)`: the search for variables that may get a view ends before nothing
  grows; a chain assigned in reverse order in a loop needs one round per link;
- line 10482, `c.no < VE_MAX_OWNED` (30);
- line 10458, `k < YASC_BORROWS_MAX_PARAMS` (27; the same constant, in the front end, drops a `borrows(p)`:
  yasc-borrows-source-past-27th-param-dropped.md);
- line 10504, `c.nfent < 16`.

By reading only: `c.nov < 16` (10590) and the second `round < 8` (10660) are limits of the same kind.

Missing condition: what a limit refuses must be followed or said, never dropped silently.

## Regression lock
none

## Likely fix
Drop `round < 8` at 10562: `c.vars` only grows and is bounded by the function's variables and temps, so the loop ends.
For the three tables set an overflow flag with its own wording, or size them (the owned and parameter bits share one
uint64_t, so those two need the warning or a wider mask).

**Fix complexity:** M
