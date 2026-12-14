# yasc method symbol TAG__NAME is cut at 511 characters: two long-named methods collide

**Status:** open · **Severity:** rejects valid code (judge verdict `error`) · **Found:** 2026-12-10 (review of decl/method.c; filed under the rejects-valid policy of 2026-12-10) · **Reported by:** Sonnet 5.5 (Claude Code), verified by Claude Opus 5.5

## Summary

`ym_method_symbol` builds `TAG__NAME` in `char buf[512]` with `snprintf`, which truncates silently.
Two methods of one struct whose names share their first ~500 characters get the same symbol, and the
second is rejected as a redefinition of the first. C has no identifier length limit (C23 5.2.4.1 sets
only a minimum of 63 significant initial characters), and tcc keeps longer plain identifiers apart.

## Reproducer

`M` is `m` repeated 520 times (`python3 -c "print('m'*520)"`):

```c
#pragma yasc
#include <stdio.h>
struct s
{
  int v;
  __attribute__((noinline)) int <M>a(const struct s *self) { return self->v + 1; }
  __attribute__((noinline)) int <M>b(const struct s *self) { return self->v + 2; }
};
__attribute__((noinline)) int run(int k)
{
  struct s o = {k};
  printf("%d\n", o.<M>a());
  printf("%d\n", o.<M>b());
  return 0;
}
int main(void) { run(10); return 0; }
// expect: 11
// expect: 12
```

tcc, every level: `error: redefinition of 's__mmm...'` / `note: previous declaration of 's__mmm...'`, no binary.
Control: the same two names as plain functions `s__<M>a`, `s__<M>b` compile and run (11, 12) on tcc and the hosts.

## Root cause

source/frontend/gen/decl/method.c: `ym_method_symbol` (called by `yasc_method_marker`) does not check the
`snprintf` result against `sizeof buf`. `ym_slot_insert` compares `fn` only within one (tag, name) slot, so
it cannot notice two names mapping to one symbol.

Missing condition: the length of `TAG__NAME` is never compared with the buffer size.

## Likely fix

Build the name in a buffer sized `strlen(tag) + 2 + strlen(name) + 1` (or a `CString`), not a fixed 512.

**Fix complexity:** S
