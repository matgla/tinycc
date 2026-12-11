# -Wlifetime: `&a[i] - &a[j]` (a pointer difference) is taken as an address of `a`, and its later use silences `a`

**Status:** open · **Severity:** correctness (missing diagnostic: yasc `= undefined` check) · **Found:** 2026-12-09 (Sonnet review of `ua_derives`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The temp-tagging pre-pass (and `ua_derives`) treats `t = x - y` as "an address of object a" when x holds `a`'s address
and y is anything (for SUB `a2` is forced to -1, so even a second address does not cancel it). The difference is an
integer. Any later use of that temp as a source goes through `ua_addr`, which calls `ua_set(a)`: "the address goes
somewhere this does not follow", so `a` counts as written.

## Reproducer
`out/p2.c` (judge: `o0`; host expects the error at line 10, tcc -O0 prints nothing):
```c
// diag: -Wlifetime
#pragma yasc
volatile long g;
int f(int k);
__attribute__((noinline)) int f(int k)
{
  char b[8] = undefined;
  g = &b[k] - &b[1];
  g = b[0]; // expect-error: read before anything is written
  return 2;
}
int main(void) { return f(3); }
```
| | line 10 |
|---|---|
| expected (the `// expect-error`) | `read before anything is written` |
| tcc -O0, -O1, -O2, -Os -Wlifetime | nothing |

Without the `g = &b[k] - &b[1];` line (`out/p3.c`) the error is reported at every level (the judge's `o0` for p3 is
only the true `unused parameter 'k'` warning the program provokes).

The IR the check sees (-O1 dump, same at the start of the pipeline):
```
0000: T0 <-- Addr[StackLoc[-12]] ADD P0
0001: T1 <-- Addr[StackLoc[-11]]
0002: T2 <-- T0 SUB T1
0003: GlobalSym(g)***DEREF*** <-- T2 [STORE]
0004: T3 <-- StackLoc[-12] [LOAD]
```
T0, T1 and T2 are all tagged as addresses of `b`; 0002 is a "derive" (no event), and the store of T2 at 0003 goes
through `ua_addr` -> `ua_set(b)`, so the read at 0004 sees `b` as written.

## Root cause
Pass: none (the -Wlifetime IR check, `un_agg_check`).
source/ir/lifetime.c:8176-8180 (temp-tagging pre-pass in `un_agg_check`): for SUB `a2` is forced to -1, so `T0 SUB T1`
is tagged with `T0`'s object even when `T1` is an address too; `ua_derives` (8081-8089) then skips it as a derive.
Missing condition: a difference of two addresses is an integer: it neither derives an address nor lets one escape.

## Regression lock
none

## Likely fix
In the pre-pass, for SUB tag only when `ua_addr(src2) < 0` (`ptr - int`). Not tagging alone is not enough: `ua_block`
would then see the SUB's two address sources and `ua_set(b)` at 0002 ("the address goes somewhere this does not
follow"). A SUB whose two sources are both addresses (of any followed object) must be skipped as no event, like a
derive, with its dest left untagged.

**Fix complexity:** S
