# A `cleanup` variable's cleanup runs when its initializer leaves the scope by `return` or `continue`

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer_alloc`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`decl_initializer_alloc` pushes the variable's cleanup onto the scope's cleanup list (init/alloc.c:912-918) before it
parses the initializer (init/alloc.c:1321). A statement expression in the initializer that leaves the scope (`return`,
`continue`, `break`, `goto`) therefore runs the cleanup on an object whose initialization never finished: the cleanup
function is called on uninitialized storage. GCC and clang run it only once the declaration is complete.

## Reproducer
```c
#include <stdio.h>
static int n;
static void c(int *p){ n++; (void)p; }
__attribute__((noinline)) int t(int a){
  int x __attribute__((cleanup(c))) = ({ if (a) return 7; 5; });
  return x;
}
int main(void){ int r = t(1); printf("%d %d\n", r, n); r = t(0); printf("%d %d\n", r, n); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `7 0` / `5 1` |
| tcc -O0, -O1 | `7 1` / `5 2` |

Judge verdict `o0` (out/b.c). out/q.c is the `continue` form (`for` loop, `continue` from the initializer of a
cleanup variable whose cleanup does `n += *p`): hosts `10 12 22`, tcc -O0/-O1 `10 12 32`, the cleanup reads the
uninitialized `x` of the skipped iteration.

## Root cause
Pass: none (front end).
- init/alloc.c:912-918: `cls` is linked into `cur_scope->cl.s` while the declaration is still being parsed.
- init/alloc.c:1321: `decl_initializer` parses the initializer afterwards; a jump out of it (block.c cleanup emission on
  `return`/`continue`) walks `cur_scope->cl.s` and finds the new entry.
Missing condition: the cleanup must be registered only after the initializer is parsed (inferred from the source order;
no pass gates it).

## Regression lock
none

## Likely fix
Move the `ad->cleanup_func` block after the initializer parse (after line 1327, for the local, non-static case), keeping
`sym` reachable for it.

**Fix complexity:** S
