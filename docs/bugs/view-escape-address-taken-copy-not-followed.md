# -Wlifetime: a view copied to a variable whose address is taken is not followed, and not said

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`q = p; g = q;` is reported, until `&q` is taken anywhere in the function: then `q` is not followed and the escape of
`p` is silent, even when the store comes before the address is taken. slot-address-to-variable-unfollowed.md is a similar
gap in the slot check.

## Reproducer
`out/v/addr2.c`, `tcc -Wlifetime -c` (judge `o0`; `out/r/addrcopy.c` has the store after `peek(&q)`):
```c
// diag: -Wlifetime
#pragma yasc
const char *?g;
void peek(inout const char *?*r);
void f(char *p);
void f(char *p)
{
  const char *?q = p;
  g = q; // expect-error: 'p' is a view
}
void h(char *p);
void h(char *p)
{
  const char *?q = p;
  g = q; // expect-error: 'p' is a view
  peek(&q);
}
int main(void)
{
  return 0;
}
```
| | line 9 (control) | line 15 |
|---|---|---|
| expected | `'p' is a view` | `'p' is a view` |
| tcc -O0, -O1, -O2, -Os | `'p' is a view` | **nothing** |

## Root cause
Pass: none (the IR lifetime check). `source/ir/lifetime.c:tcc_ir_view_escape_check` line 10631: a VAR destination is added
to `c.vars` only if `!lt_vreg_addrtaken(ir, dv)`; the flag holds for the whole function. A view parameter whose own address
is taken is followed (`out/l.c`), so only copies are lost.

Missing condition: a variable that receives a view is followed, or the check says it stopped following it.

## Regression lock
none

## Likely fix
Follow it anyway: this is a "may" analysis (the joins are unions), and the variable holds the view until something writes
it. A write through the address can add a value the check does not see, which is no worse than today.

**Fix complexity:** S
