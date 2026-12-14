# -Wlifetime: a parameter's owned member reached by a variable index (`free(bs[i].buf)`) is left freed at return without an error; the constant index `bs[1].buf` is reported

**Status:** open · **Severity:** correctness (false negative: missing error, dangling owned pointer in the caller) · **Found:** 2026-12-11 (Sonnet review of `lt_exit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The self rule of `lt_exit` ("a view parameter's owned member may not be left freed or moved: the caller's struct still
owns it") is applied only to member paths without a variable index. `free(bs[1].buf)` through an `inout struct box *bs`
is an error at return; `free(bs[i].buf)` is accepted, also through a read-only `struct box *bs`. The caller's array then
holds a freed owned pointer.

## Reproducer
`out/e1.c` (functions r5, r6; `// diag: -Wlifetime -Wno-missing-prototypes`, `#pragma yasc`), reduced:
```c
#pragma yasc
void free(drop void *?owned p);
struct box { char *?owned buf; int n; };
void r5(inout struct box *bs, int i) { free(bs[i].buf); }   /* line 4-7: silent */
void r9(struct box *bs, int i)       { free(bs[i].buf); }   /* read-only view: silent */
void r6(inout struct box *bs)        { free(bs[1].buf); }   /* reported */
```

| | diagnostics |
|---|---|
| expected | an error at the end of r5 and r9: `'bs[i].buf' is freed when 'r5' returns: 'bs' still owns it ...` |
| tcc -O0, -O1, -O2, -Os | only `'bs[1].buf' is freed when 'r6' returns: 'bs' still owns it -- give it a new value or null` (and the `drop inout` warnings) |

The check reads the raw IR: every level is the same.

## Root cause
Pass: none (the -Wlifetime check, source/ir/lifetime.c).
- lifetime.c:5296 (lt_exit, self-rule loop): `c->pidx[k] >= 0` -> `continue`. A path recorded with a variable index
  (lifetime.c:2712 `c->pidx[k] = ix`) is never checked at an exit, though its state is followed (a write of the index
  forgets it, lifetime.c:4729), so a freed state at the exit is still that element's.
Missing condition: the self rule must also hold for a member path with a variable index whose index was not rewritten
(the path still exists at the exit).

`out/e1.c` r4 (`struct box *p = b + i; free(p->buf);`) is silent too; it goes through a copy of the parameter as well
(see drop-param-alias-false-not-freed.md), its cause was not separated.

## Regression lock
none

## Likely fix
Drop the `c->pidx[k] >= 0` exclusion from the self-rule loop (lines 5293-5332), keeping the forget-on-index-write
(lifetime.c:4729) so a rewritten index still drops the path.

**Fix complexity:** S
