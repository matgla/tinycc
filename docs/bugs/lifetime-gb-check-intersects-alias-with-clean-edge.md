# `-Wlifetime` `gb_check`: `alias` bit intersected across live edges causes false-positive borrow error after `if`

**Status:** open · **Severity:** correctness (false-positive `-Wlifetime` error, every level) · **Found:** 2026-12-14 (review of `gb_block` / `gb_check`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When an array slot's owner `arr[i].file` is freed inside `if (cond)`, `gb_kill_as` marks an alias candidate `arr[j].trans` as killed-only-by-alias (`dead = 1, alias = 1`), while the fallthrough path keeps `dead = 0, alias = 0`. At the CFG join block, `gb_check` merges `dead` by bitwise OR (`ti[0] |= c.dead`) and merges `alias` by bitwise AND (`ti[3] &= c.alias`) across all predecessors, including predecessors where `dead == 0` and `alias == 0`. That clears `alias` on the joined state so the subsequent reset `arr[i].trans = nullptr;` fails to clear `arr[j].trans` at `gb_block` line 14522, emitting a spurious use/borrow error even though the unconditional straight-line equivalent passes cleanly.

## Reproducer
`/tmp/tinycc-review/lt_alias_join.yc` vs `/tmp/tinycc-review/lt_controls.yc` (`ctl_alias`):
```c
#pragma yasc
void free(drop void *?owned p);
struct zone {
    unsigned char *?owned(free) file;
    const unsigned char *?borrows(file) trans;
};
static struct zone arr[4];

int test_alias_join(int cond, int i, int j) {
    int r = arr[j].trans ? 1 : 0;
    if (cond) {
        free(move(arr[i].file));
        arr[i].file = nullptr;
    }
    arr[i].trans = nullptr;
    return r;
}
```
Compiled with `./armv8m-tcc -Wlifetime -O0 -c`:
- Control (same `free` and `arr[i].file = nullptr` executed unconditionally before `arr[i].trans = nullptr`, `ctl_alias`): compiles with **no** lifetime error (`rc=0`).
- `test_alias_join` (`if (cond)`): fails (`rc=1`) with:
  ```
  error: 'arr[j].trans' borrows from 'arr[i].file', which is freed or changed here: set 'arr[j].trans' again (or to nullptr) before 'test_alias_join' returns
  ```

## Root cause
Pass: none (`-Wlifetime`). `source/ir/lifetime.c`, `gb_check`, line 14701:
- Inside `gb_kill_as` (`14315`), `arr[j].trans` is marked `dead = 1`, `alias = 1` on the `if (cond)` branch, while on the fallthrough branch `dead = 0`, `alias = 0`.
- At the join (`14695-14702`), `ti[0] |= c.dead` sets bit `j`, whereas `ti[3] &= c.alias` intersects `alias` with `0` from the path on which bit `j` was not dead (`!((c.dead >> j) & 1)`).
- At `arr[i].trans = nullptr;` in `gb_block` (`14521-14524`), `((c->alias & c->dead) >> k2) & 1` evaluates to `0`, so `arr[j].trans` stays `dead`.

Missing condition: when joining `alias` across CFG predecessors, a predecessor where borrower `j` is not dead (`!((c.dead >> j) & 1)`) must not clear `ti[3]`'s `alias` bit (only predecessors that actually killed borrower `j` as an own/non-alias kill may clear `alias`).

## Regression lock
none.

## Likely fix
At `lifetime.c:14701`, join `alias` only across dead paths: replace `ti[3] &= c.alias` with `ti[3] &= (c.alias | ~c.dead)` (and treat a first path vs join consistently so non-dead edges never strip `alias`).

**Fix complexity:** S
