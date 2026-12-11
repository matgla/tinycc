# -Wlifetime: a copy of a pointer that borrows from a `?:` of two owners is not followed

**Status:** open · **Severity:** correctness (missing diagnostic, use after free accepted) · **Found:** 2026-12-09 (Sonnet review of lifetime.c `lt_src_glob` group) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`p = c ? a : b;` makes `p` borrow from both owners (a global temp joins the two definitions) and a use of `p` after
`free(move(a))` is reported. A copy `q = p` or an offset `q = p + 1` is not followed: use of `q` after the owner was
freed is silent. The same copy is followed when `p` got its two owners from straight-line / if-else assignments.

## Reproducer
```c
// diag: -Wlifetime
#pragma yasc
void free(drop void *?owned p);
void use(char *p);
void f(int c, char *owned a, char *owned b);
void f(int c, char *owned a, char *owned b)
{
  char *p = c ? a : b;
  char *q = p;          // also: char *q = p + 1;  /  1 + p
  free(move(a));
  use(q); // expect-error: used after
  free(move(b));
}
```
| | diagnostics |
|---|---|
| expected (as for `use(p)`, and for c1.c below) | line 11: 'q' may be used after 'a', which it may borrow from, was freed |
| tcc -O0, -O1, -O2, -Os -Wlifetime | **none** (judge `o0` at -O0; levels run by hand) |

`use(p)` instead of `use(q)` reports it. Files: out/a1.c (p + 1), out/b2.c (copy), out/b3.c (1 + p).
`p = a; if (c) p = b; q = p;` (out/c1.c) is reported correctly.

## Root cause
Pass: none (IR lifetime check). source/ir/lifetime.c, lt_src_bvar (3487) via lt_borrow_from/lt_src_brow, in the collect pass (~5215-5245). When `q = p`
is collected, `p`'s owners arrived through a global temp (LT_BOWN_VIA), so `c->borrow[p]` is still not -2 (it is set to -2
only after collection, ~7041-7048). lt_src_bvar requires `c->borrow[v] == -2`, returns -1; lt_src_glob finds no global
temp for the copy either; `q` gets no owners and no row. (Read from the source, consistent with the c1.c control where
`p`'s two owners come from direct copies and `borrow[p]` becomes -2 during collection; not confirmed by a patched build.)

## Regression lock
none

## Likely fix
In lt_src_bvar accept `c->vbcnt[v] & LT_BOWN_VIA` (or `vbcnt[v]>=1`) while `c->collect`, not only `borrow[v]==-2`; or
run the collection to a fixed point.

Missing condition: a copy of / offset from a variable whose owners were collected through a global temp must inherit its owners.

**Fix complexity:** M
