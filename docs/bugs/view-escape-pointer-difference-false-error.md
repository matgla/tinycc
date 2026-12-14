# -Wlifetime: storing `e - s` (an integer) is rejected as "'e' is a view"

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A difference of two view pointers carries the view's bits. Storing the length in a global is a compile error in yasc.
(`ua-derives-sub-of-two-addresses.md` is the same confusion in the uninitialized check.)

## Reproducer
`out/r/ptrdiff.c`, `tcc -Wlifetime -c`:

```c
// diag: -Wlifetime
#pragma yasc
int g_len;
void f(char *s, char *e);
void f(char *s, char *e)
{
  g_len = cast<as(int)>(e - s);
}
int main(void)
{
  return 0;
}
```

-O0, -O1, -O2, -Os:
`ptrdiff.c:7: error: 'e' is a view: it cannot leave the function (it is stored in global 'g_len')`. Judge: `o0`.
The usual length loop is refused the same way: `char *e = s; while (*e) e++; g_len = cast<as(int)>(e - s);`
(`out/v/diff2.c`: `10: error: 's' is a view`, judge `o0`).

## Root cause
Pass: none (the IR lifetime check), read from the source. `source/ir/lifetime.c`, `ve_block` of `tcc_ir_view_escape_check`:
`val = (v1 & VE_SRC ? v1 : (q->op == TCCIR_OP_ADD ? v2 : 0))` gives a SUB of two pointers the left one's bits
(line 10308). The prepass (lines 10609-10622) follows the variable the same way.

Missing condition: a SUB whose two operands are pointers is an integer and points nowhere.

## Regression lock
none

## Likely fix
`val = 0` for a SUB whose second operand also has `VE_SRC` bits (or is a pointer).

**Fix complexity:** S
