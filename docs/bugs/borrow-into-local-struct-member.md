# -Wlifetime: a view stored in a local struct's member does not borrow from the owner

**Status:** open · **Severity:** correctness (false negative, use after free) · **Found:** 2026-12-03 (review of lt_instr) · **Reported by:** claude-sonnet-5-5

## Summary
`struct V v = {.buf = p}` (member `char *buf` is a view) with `p` owned: after `free(p)`, `use(v.buf)` is accepted. The same
with a plain local `char *r = p` is reported.

## Reproducer
`out/borrow_into_local_struct_member.c`
```
$ armv8m-tcc -ccompat -Wlifetime -O0 -c out/borrow_into_local_struct_member.c -o /tmp/x.o     (also -O2)
(no output, rc=0)
```

## Root cause
source/ir/lifetime.c: lt_instr, the store into a member (lines 4653-4691) only updates the member's null/ownership bits; a member
that is not owned gets no borrow record, unlike a variable (lines 5198-5245, `lt_borrow_from`).
Missing condition: a store of a pointer borrowing from owner `o` into a member path must make the member borrow from `o`.
`yasc-view-of-ended-block-accepted.md` is the neighbouring known gap (block end), not this.

## Likely fix
Give member paths a borrow row (`vbset`-like) filled in the store branch at 4656-4673, and report the use in lt_use.

**Fix complexity:** L
