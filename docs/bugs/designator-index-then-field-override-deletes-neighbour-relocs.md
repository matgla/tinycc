# Re-initializing `[i].member` in a static initializer deletes the relocations of the following members

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `decl_designator`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a designator such as `[0].a`, `elem_size` stays the size of the whole array element while the offset `c` is that of
the member. `decl_design_delrels(p->sec, c, elem_size * nb_elems)` then removes relocations beyond the member, in its
siblings and possibly in the next element. A pointer that was already initialized becomes null (or a bare addend).

## Reproducer
`out/a.c`:
```c
#include <stdio.h>
int x = 11, y = 22;
struct S { int a; int *p; };
static struct S s[2] = { [0].p = &x, [1].p = &y, [0].a = 5 };
int main(void) {
  printf("%d\n", s[0].a);
  printf("%d\n", s[0].p ? *s[0].p : -1);
  printf("%d\n", *s[1].p);
  return 0;
}
```
Hosts: `5 11 22`. tcc -O0: `5 -1 22` (judge verdict `o0`; the fault is in the front end, so no pass is involved); -O1 and -O2 the same (`tcc_run`).
Control `out/a_ctl.c` (`.a` written first) matches the hosts.

## Root cause
Pass: none (front end).
`source/frontend/gen/init/initializer.c: decl_designator`, lines 860 and 927-935. The array step sets `elem_size`, a
later `.field` step does not reset it, and `if (!elem_size)` keeps the stale value.
Missing condition: the range whose relocations are deleted must be only the bytes of the object the designator ends at.

## Regression lock
none

## Likely fix
Set `elem_size = 0` in the `.field` branch (and the `field:` form), so line 928 computes the member's size. The same
value feeds `al` (line 995), which is overestimated today.

**Fix complexity:** S
