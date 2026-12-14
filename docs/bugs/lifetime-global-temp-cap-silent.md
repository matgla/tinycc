# -Wlifetime: past 1024 cross-block temps in one function, a view's borrow is silently not followed

**Status:** open · **Severity:** correctness (checker false negative) · **Found:** 2026-12-03 (review of tcc_ir_lifetime_check) · **Reported by:** claude-sonnet-5-5

## Summary
A function with more than about 1024 temps that live across blocks (each `k ? x : y` makes one or two) loses the borrow
of a view assigned from a later such temp: `use(v)` after `free(b)` is not reported, and no "not followed" note is said.

## Reproducer
`out/gtemp_500.c` (500 ternaries, then `char *v = k ? a : b; free(a); free(b); use(v);`) and `out/gtemp_520.c` (520).
```
armv8m-tcc -ccompat -Wlifetime -c -O0 out/gtemp_500.c -o /dev/null
gtemp_500.c:515: warning: 'v' may be used after 'b', which it may borrow from, was freed
gtemp_500.c:514: note: 'b' was freed here
armv8m-tcc -ccompat -Wlifetime -c -O0 out/gtemp_520.c -o /dev/null
(no output; same at -O2)
```

## Root cause
source/ir/lifetime.c: tcc_ir_lifetime_check, line 6729: `if (tdef[pos] == -2 && c.nglob < 1024) c.tglob[pos] = c.nglob++;`.
A temp over the cap gets no global slot (tglob stays -1), so its alias/owner state is dropped at the block edge. Nothing
is reported when the cap is hit (compare "may borrow from more than 8 owners" for LT_MAX_BOWN).

Missing condition: when c.nglob reaches 1024 the check must say it stopped following (or mark every variable it could have fed untracked), never lose the state silently.

## Likely fix
Emit a -Wlifetime note once per function when a temp is refused a slot, and treat variables assigned from such a temp as
`borrow = -2` (unknown) so that uses are reported conservatively; or grow the cap with the function.

**Fix complexity:** S
