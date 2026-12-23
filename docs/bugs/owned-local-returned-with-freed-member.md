# -Wlifetime: an owned local returned, stored or handed on after one of its owned members was freed is accepted

**Status:** closed (fixed in `source/ir/lifetime.c`: `lt_check_moved_members` checks tracked owned member paths before returning, storing, or passing an owned local to a non-drop `owned` parameter) · **Severity:** correctness (false negative: dangling owned member escapes) · **Found:** 2026-12-03 (review of ve_block) · **Reported by:** claude-sonnet-5-5

## Summary
`free(b->buf)` on a local `struct box *owned b`, then `return b` (or `return move(b)`, `keep = move(b)`, `take(move(b))`),
gives no diagnostic. The caller receives a struct whose `buf` points at freed memory. The same `free(b->buf)` followed by a
use of `b->buf` is reported (c2.c), and through an `inout` parameter the exit is reported ("freed when 'f' returns").

## Reproducer
out/e2.c (prelude inline in the file: `struct box { char *owned buf; int n; };`, `void free(drop void *?owned p);`):
```c
struct box *owned mk(void);
struct box *owned f(void) { struct box *owned b = mk(); free(b->buf); return b; }
```
Command: `armv8m-tcc -Wno-missing-prototypes -c -fmax-errors=0 -O0 e2.c -o x.o` (and -O2): no output. Same for out/e1.c
(`return move(b)`), out/d1.c (`?owned`, null checked), out/d2.c (`keep = move(b)`), out/d3.c (`take(move(b))`).

## Root cause
lifetime.c: ve_block lines 10074-10089 only handle dead members that are borrows(member) sources (ve_item_outlives), and
lt_exit (about line 5280) checks a freed owned member only for `view` parameter bases (lt_selfp). A local owner leaving the
function through return/store/owned parameter with a freed owned member is looked at by neither.

Missing condition: when an owned variable is returned, stored or moved to an owned parameter, none of its tracked owned member paths may be in the freed state.

## Likely fix
In the move-out of an owned variable (return, store, owned arg), scan the member paths (c->pbase == that variable) for the
freed state and warn like lt_exit does ("'b->buf' is freed when it leaves ...").

**Fix complexity:** M
