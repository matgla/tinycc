# `-Wlifetime` `gb_check`: misses global-borrow use-after-free when a later argument spans CFG blocks

**Status:** open · **Severity:** correctness (missing `-Wlifetime` diagnostic) · **Found:** 2026-12-14 (review of `gb_block` / `gb_check`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
`gb_check` zeroes `c.pend` (`memset(c.pend, 0, ...)`) at the beginning of every basic block and never propagates pending argument markers across CFG edges. When a call's argument frees or borrows a global owner (`FUNCPARAMVAL`) in one basic block, and a later argument contains control flow (`?:`, `&&`, `||`) that puts the `FUNCCALLVAL`/`FUNCCALLVOID` into a later block, `c->pend[call_id]` has been wiped to `0` by the time `gb_block` visits the call. Global borrowers of that owner are never invalidated (`gb_kill`).

## Reproducer
`/tmp/tinycc-review/lt_checks.yc` vs `/tmp/tinycc-review/lt_controls.yc`:
```c
#pragma yasc
void free2(drop void *?owned p, int x);
static unsigned char *?owned(free) zfile;
static const unsigned char *?borrows(zfile) ztrans;

void bad_gb(int c) {
    free2(move(zfile), c ? 1 : 2);
}
```
Compiled with `./armv8m-tcc -Wlifetime -O0 -c`:
- Control `free2(move(zfile), 1);` (`ctl_gb`): `error: 'ztrans' borrows from 'zfile', which is freed or changed here: set 'ztrans' again (or to nullptr) before 'ctl_gb' returns`.
- Reproducer `free2(move(zfile), c ? 1 : 2);` (`bad_gb`): compiles cleanly with zero lifetime diagnostics (`rc=0`).

## Root cause
Pass: none (`-Wlifetime`). `source/ir/lifetime.c`, `gb_check`, lines 14680 and 14715:
```c
gb_load_state(&c, in + (size_t)b * GB_W);
memset(c.pend, 0, (c.ncalls + 1) * sizeof(uint64_t));
gb_block(&c, b);
```
Because `c.pend` is cleared on every basic block entry (instead of merged along CFG edges or resolved directly from the call's parameter operands across blocks), any multi-block argument expression between `FUNCPARAMVAL` and `FUNCCALL` erases the pending bits before `gb_block` checks `c->pend[cid]` at `14385-14408`.

Missing condition: `pend[call_id]` state accumulated at `FUNCPARAMVAL` must survive across intermediate basic blocks up to the matching `FUNCCALL`, or `gb_block` must inspect all arguments of `call_id` regardless of block boundaries.

## Regression lock
none.

## Likely fix
Instead of relying on per-block `c.pend` populated in linear scan order, record per-call owner-kill bitmasks precomputed over all `FUNCPARAMVAL`s of each `call_id` (or propagate `pend` masks alongside `in[]` in the RPO dataflow loop).

**Fix complexity:** M
