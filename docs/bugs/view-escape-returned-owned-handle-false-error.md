# -Wlifetime: a handle kept in a global view and returned as owned is rejected

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`g = a; return a;` is accepted for an owned pointer and is an error for an owned int handle.

## Reproducer
`out/r/handle.c`, `tcc -Wlifetime -c`:

```c
// diag: -Wlifetime
#pragma yasc
int ?owned(close) open(char *p, int flags);
@discard int close(int drop owned(close) fd);
void *?owned mk(void);
int view g_fd;
const void *?g_p;
void *?owned ptr(void);
void *?owned ptr(void)
{
  void *?owned a = mk();
  g_p = a;
  return a;
}
int ?owned(close) f(void);
int ?owned(close) f(void)
{
  int ?owned(close) fd = open("a", 0);
  g_fd = fd;
  return fd;
}
int main(void)
{
  return 0;
}
```

-O0, -O1, -O2, -Os:
`handle.c:19: error: a view of 'fd' is stored in global 'g_fd', which outlives it` (line 12, the pointer, is silent).
Judge: `o0`.

## Root cause
Pass: none (the IR lifetime check), read from the source. `source/ir/lifetime.c:tcc_ir_view_escape_check` line 10507: `c.ret_owned` needs `VT_BTYPE == VT_PTR`, so returning
a handle never sets `c.moved`. Line 10461 does accept handles (`type_is_handle`) for parameters.

Missing condition: returning an owned handle moves the owner out, as returning an owned pointer does.

## Regression lock
none

## Likely fix
`(VT_BTYPE == VT_PTR || type_is_handle(rt)) && (type_yasc(rt) & YASC_OWNED)`. The other checks of the file
(lines 6477, 12809, 14658) already ask only for YASC_OWNED. Line 10512 has the same pointer-only
test for view results (not shown to misbehave).

**Fix complexity:** S
