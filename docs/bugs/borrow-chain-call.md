# -Wlifetime: a borrowing call's result is not followed when the argument is itself a borrow

**Status:** closed (fixed in `source/ir/lifetime.c`: `FUNCPARAMVAL` for `call->borrows` resolves non-owned borrowing arguments through `c->borrow[o]` and `c->vbset[pv]` into `call_bsrc`/`call_bset`) · **Severity:** correctness (false negative, use after free) · **Found:** 2026-12-03 (review of lt_instr) · **Reported by:** claude-sonnet-5-5

## Summary
`r = first(p)` (result `borrows(s)` from owned `p`) is followed, so `free(p); use(r)` is reported. When the argument is a
borrow of `p` (`r2 = first(r)`, or `r2 = first(p + 1)` through a variable), `r2` is not tied to `p` and the use after free is silent.

## Reproducer
`out/borrow_chain_call.c`, `out/borrow_offset_then_call.c`
```
$ armv8m-tcc -ccompat -Wlifetime -O0 -c out/borrow_chain_call.c -o /tmp/x.o      (also -O2)
(no output, rc=0)
```
Control: `char *r2 = r;` instead of `first(r)` gives `'r2' is used after 'p', which it borrows from, was freed`.

## Root cause
source/ir/lifetime.c: lt_instr, lines 4415-4426: the owner of a borrowing call's result is recorded in `call_bsrc` only when
`lt_owned(c, o)` holds for the argument's variable (line 4425). A `view` variable `r` is not owned, so no owner is recorded.
Missing condition: when the argument variable is a borrow, the call's result borrows from that variable's owners (the set the
copy path uses: `lt_src_bvar` / `vbset`, lines 5218-5231).

## Likely fix
Where line 4424 finds `o` not owned, take its owner set (`vbset[o]`) and record it for the call (call_bsrc is a single owner
or -2, so several owners need the set), or treat the call like a copy of `r`.

**Fix complexity:** M
