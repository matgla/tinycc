# ssa:gvn counts a pointee write through a PARAM as a write to its own cell

**Status:** closed (fixed 2026-12-24: `gvn_param_scan` ignores `STORE_INDEXED` and deref `STORE` (`IROP_TAG_VREG && is_lval`) dests since they write the pointee, not the PARAM's own cell) · **Severity:** performance (missed optimisation) · **Found:** 2026-12-04 (while fixing
[gvn-local-cache-keeps-address-taken-param-over-store](gvn-local-cache-keeps-address-taken-param-over-store.md)) · **Reported by:** qwen4-35b-iq4_xs

## Summary
`gvn_param_scan` (source/opt/ssa/scalar/gvn.c) marks a PARAM as mutated when the `dest_vreg` of any instruction that has a dest is
the PARAM. The dest of a deref store (`P0***DEREF*** <-- v`) or of an indexed store (`P0 <-- v STORE_INDEXED #k`) decodes to the
base PARAM, so a PARAM that is only ever written through its pointee lands in `param_mutated` — whose comment says the bit means
"its value changes mid-function". That is false for a pointee write: the PARAM's own cell, the pointer value a plain (non-lval)
read keys on, is never written. Two different facts are conflated: "the pointee was written" and "the PARAM's cell was written".
Only the latter (plus an LEA of the PARAM, plus the static chain) can make a plain read of the PARAM unsafe as a value number.

## Reproducer
No standalone program: a shape with a repeated plain read of a PARAM that is written through its pointee folds away before
ssa:gvn. The measured cost is in `tests/ir_tests/491_block_copy_last_word_live.c` (`next`): its copy loop writes through `it`
every iteration (`it->n++` → `P1***DEREF*** <-- T26`), and `it` is never address-taken. Building the local-cache kill rule the
address-taken-PARAM report proposes — "kill an entry when a source is a non-stable PARAM", i.e. `!gvn_param_is_stable` — kills the
entry keyed on `P1 ADD #4` across those stores: the second `it + 4` loses its CSE (base: `T18 <-- T9 [ASSIGN]`; conflated rule:
`T18 <-- P1 ADD #4`) and `next` grows 1 byte at -O2/-Os. The shipped fix keys the kill rule on the live interval's `addrtaken`
flag instead, and `next`'s IR stays byte-identical to base.

## Root cause
`source/opt/ssa/scalar/gvn.c`, `gvn_param_scan`: the dest loop calls `tcc_ir_op_dest_vreg` for every instruction with a dest; a
deref/indexed store's dest decodes to the base PARAM, so the pointee write sets the bit. The bitmap's single consumer,
`gvn_src_class`, then returns class 1 (block-local) for plain reads of such a PARAM instead of class 0 (dominator scope), and any
kill rule built on `gvn_param_is_stable` over-invalidates (the measurement above). The cross-block consequence — plain reads of a
pointee-written PARAM can no longer be CSE'd across blocks — follows from the class demotion; it has no standalone reproducer yet
(see Reproducer).

## Regression lock
None. `tests/ir_tests/491_block_copy_last_word_live.c` pins the CSE that must survive the pointee writes (the measurement above).

## Likely fix
Narrow the marking: set the bit only for an LEA of the PARAM, a direct (non-deref) dest write to it, or the static chain — not
for a deref/indexed store's base. The dest operand's lval/deref flag tells the memory write apart from a direct cell write (check
the STORE_INDEXED encoding when fixing). `gvn_src_class` can then keep numbering plain reads of a pointee-written PARAM at
dominator scope — sound, because nothing in the function writes that cell. The local-cache kill rule from
gvn-local-cache-keeps-address-taken-param-over-store already uses the precise signal (live-interval `addrtaken`) and needs no
change.

**Fix complexity:** S