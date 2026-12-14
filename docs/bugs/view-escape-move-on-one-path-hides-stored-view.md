# -Wlifetime: a return on one path hides a global view of a pointer freed on another

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The error path frees an owned pointer whose view is already in a global. Because the other path returns it, nothing is said.

## Reproducer
`out/r/moved.c`, `tcc -Wlifetime -c`:

```c
// diag: -Wlifetime
#pragma yasc
char *?owned mk(void);
@discard int rel(drop char *owned p);
const char *?g;
char *?owned f(int k);
char *?owned f(int k)
{
  char *?owned a = mk();
  if (!a)
    return nullptr;
  g = a; // expect-warning: a view of 'a' is stored in global 'g'
  if (k)
  {
    rel(a);
    return nullptr;
  }
  return a;
}
int main(void)
{
  return 0;
}
```

-O0, -O1, -O2, -Os: no diagnostic. Judge: `o0`.
Control `out/v/moved2.c` (no `return a` path, `rel(a)` only): `12: error: a view of 'a' is stored in global 'g', which
outlives it` at every level.

## Root cause
Pass: none (the IR lifetime check), read from the source. `source/ir/lifetime.c:tcc_ir_view_escape_check` line 10727: `c.moved` is one bit per owner for the whole function;
any return or owned hand-over on any path drops every candidate of that owner.

Missing condition: a move excuses a stored view only if every path from the store moves the owner (none drops it).

## Regression lock
none

## Likely fix
Make "moved" part of the block state (AND over paths from each candidate), or drop a candidate only if no path from
it frees or leaves scope without moving.

**Fix complexity:** M
