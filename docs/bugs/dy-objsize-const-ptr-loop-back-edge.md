# __builtin_dynamic_object_size gives a stale size in a loop body (const pointer, malloc(n))

**Status:** closed (fixed 2026-12-23: `objsize_push_dynamic` refuses a dynamic `nsym` fallback when `loop_scope && !block_declared_in_loop(n)`) · **Severity:** correctness (a wrong size, also the one the fortify checks use) · **Found:** 2026-12-22 (variant of `dy-objsize-const-ptr-back-edge.md`, found while writing its regression test) · **Reported by:** muse-glimmer

## Summary
`p = malloc(n)` with a variable `n` is given the run-time value of `n` as its
size. The compiler checks only that `n` has no *store in the text* between the
allocation and the use (`os_stores` count). A use in a loop body that began
after the allocation is reached again through the loop back edge and sees the
value of a later store in the body. For an ordinary pointer the loop check
stops it (`os_usable` refuses a variable declared before the loop), but a
`const` pointer is exempt from that check, so the hole stays open for it.

## Reproducer
Any -O:

```c
#include <stdio.h>
#include <stdlib.h>
__attribute__((noinline)) unsigned long long f(int n) {
  void *const p = malloc(n);
  unsigned long long r = 0;
  int i = 0;
  while (i < 3) {
    r += __builtin_dynamic_object_size(p, 0);
    n = 100;
    ++i;
  }
  free(p);
  return r;
}
int main(void) { printf("%llu\n", f(7)); return 0; }
```

| level | output |
|---|---|
| gcc -O2 | 21 (7 + 7 + 7) |
| tcc -O0 / -O1 / -O2 / -Os | 207 (7 + 100 + 100) |

The object is 7 bytes on every pass; the second and third answers are wrong.
The same shape with a non-const `p` gives `(size_t)-1` on every pass in tcc.

## Root cause
`source/frontend/gen/builtin/objsize.c`: `os_usable` returns 1 at once for a
`VT_CONSTANT` pointer (line 142), before the `objsize_loop_hdr` check and the
`!loop_scope || block_declared_in_loop(s)` check that stop ordinary pointers
declared before a loop. `objsize_push_dynamic` then accepts the dynamic size
when `f->os_stores == oi->h.nstores` (line 768), which only counts stores
parsed *before* the use in the text; the store to `n` after the use in the
body has not been parsed yet at the first use. This is the structured-loop
form of the missing "no back edge between the allocation and the use"
condition; the goto-label form is `dy-objsize-const-ptr-back-edge.md`.

## Regression lock
`tests/ir_tests/1169_dy_objsize_const_ptr_while.c` (registered `--xfail`
pointing at this report).

## Likely fix
Refuse the dynamic size in `objsize_push_dynamic` when the followed pointer
was declared before the innermost loop (like the non-const `os_usable` check,
but for the dynamic size only, so a constant-size allocation through a const
pointer in a loop keeps its static answer), or mark a `nsym`-carrying heap
record as passed-by-a-loop when the loop body is entered.

**Fix complexity:** M
