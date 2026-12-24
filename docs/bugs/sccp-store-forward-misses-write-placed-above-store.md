# ssa:sccp forwards a store past a write that is placed above it in the IR

**Status:** closed (fixed 2026-12-24: `sccp_path_leaves_linear_range` walks CFG predecessors from `load_block` back to `store_block` and returns BOTTOM if any path visits a block outside `[store_block, load_block]` in IR index order) · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `sccp_loop_writes_slot_between`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

To forward a store from a dominating block, sccp looks for writes only in the instructions linearly between the store
and the load, and in loops wholly inside that range. A path that jumps back above the store, writes the slot and goes
on to the load is in neither. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int k)
{
  int a[4];
  a[1] = 1; a[2] = 2; a[3] = 3;
  goto S;
W:
  a[0] = 9;
  goto L;
S:
  a[0] = 5;
  if (c) goto W;
L:;
  int r = 0; if (a[0] == 5) r = 100; else r = 200; return r + a[k & 3];
}
int main(void) { int x = f(1, 1); int y = f(0, 2); printf("%d %d\n", x, y); return 0; }
```

| build | output |
|---|---|
| clang, gcc, tcc -O0 | `201 102` |
| tcc -O1, -O2, -Os | `101 102` |
| tcc -O1 `TCC_DISABLE_PASS=ssa:sccp` | `201 102` |

The IR interpreter names `ssa:sccp`. Programs: `out/rep.c` (this one), `out/a2.c` (the same with `L:` before a declaration); `out/c2.c` (the write is in a loop above the store);
`out/d2.c` (the write is a call through an escaped pointer), all judged "hit" and right with `ssa:sccp` off.

## Root cause

Pass: `ssa:sccp`. `source/opt/ssa/scalar/sccp.c`, called from `sccp_resolve_stack_load_raw` (lines 1010-1022):

- `sccp_no_aliasing_between` and `sccp_resolved_stack_write_between` scan `store_idx+1 .. load_idx-1`. The comment (line 651)
  "Any store-to-load path is a subset of the linear IR range" is false when a path takes a backward jump.
- `sccp_loop_writes_slot_between` (line 852) takes only loops with `start_idx > from_idx && end_idx < to_idx`. In the
  program the back edge `if (c) goto W` makes a range that starts above the store, so it is skipped.
- `sccp_loop_clobbers_slot` looks only at ranges that contain the load.

Missing condition: every instruction on any CFG path from the store to the load (not passing the store again) must be
checked for a write of the slot, including those whose index is below the store's.

## Regression lock

None.

## Likely fix

Walk the CFG backwards from the load block to the store block and scan every block met, instead of the index range.
Smaller: answer BOTTOM when any jump in `(store_idx, load_idx)`, or in a block reached from there, targets an index at
or below `store_idx`.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `sccp_resolve_stack_load_raw`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The dominator walk finds a constant store S for a load, then looks for clobbers only in the linear range `(S, load)`.
Code that runs after S can be laid out before S (a `goto` backwards from S, then forwards to the load). Its writes are not seen.

## Reproducer

```c
#include <stdio.h>
struct P { int x, y, z; };
__attribute__((noinline)) void g(struct P *p) { p->y += 0; }
__attribute__((noinline)) int f(int c, int d)
{
  struct P p;
  int r;
  p.y = d;
  g(&p);
  if (d > 100)
    goto S;
  return -1;
L:
  if (c)
    p.x = 5;
  goto Out;
S:
  p.x = 1;
  goto L;
Out:
  r = p.x;
  return r * 10 + p.y;
}
int main(void)
{
  printf("%d\n", f(1, 200));
  printf("%d\n", f(0, 200));
  return 0;
}
```

| build | output |
|---|---|
| clang, gcc, tcc -O0 | `250 210` |
| tcc -O1, -O2, -Os | `210 210` |
| tcc -O1 `TCC_DISABLE_PASS=ssa:sccp` | `250 210` |

The judge's IR interpreter names `ssa:sccp`. The same with an `int a[2]` in place of the struct (pack `out/e.c`).

## Root cause

Pass: `ssa:sccp`. `source/opt/ssa/scalar/sccp.c:sccp_resolve_stack_load_raw`, lines 1019-1022 (`sccp_resolved_stack_write_between` for an
entry-block store, `sccp_no_aliasing_between` otherwise; both scan
`store_idx+1 .. load_idx-1` only). Its comment (line 651) "Any store-to-load path is a subset of the linear IR range" is false.
`sccp_loop_clobbers_slot` does not help: the load is outside the backward-jump range `[L, goto L]`.
`sccp_loop_writes_slot_between` (line 852) skips that range because it starts before the store.

Missing condition: every instruction on every CFG path from the store to the load is checked, not only those between them in index order.

## Regression lock

None.

## Likely fix

Walk CFG predecessors from the load's block back to the store's block and check every block reached, for both the entry-block
and the other store. A cheaper conservative form: give up if any jump or switch entry inside `(store, load]` or leaving it
connects to code outside the range.

**Fix complexity:** M
