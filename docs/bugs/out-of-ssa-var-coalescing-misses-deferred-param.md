# Out-of-SSA VAR coalescing does not count a PARAM's read at its CALL

**Status:** open · **Severity:** correctness (suspected) · **Found:** 2026-12-23 (by reading) · **Reported by:** claude-sonnet-5-6

## Summary

A PARAM's source is read at its CALL. `ssa_deconstruct_coalesce_disjoint_vars` builds VAR liveness and
interference from textual operands only, so a source last named by its PARAM is dead between the PARAM and the
CALL. A VAR written there may then be merged with it and overwrite the argument.

## Reproducer

None: found by reading. The sibling `ssa_deconstruct_coalesce_copies` had the same hole and miscompiled the IR of
`tests/ir_tests/1183_deferred_param_loop_phi_coalesce.c` (`scripts/ir_check.py` reported it after `ssa:early`; the
allocator's own check kept the machine code right).

## Root cause

`source/ir/regalloc_phi.c`, `ssa_deconstruct_coalesce_disjoint_vars`: neither the backward dataflow nor the
interference walk adds a call's PARAM sources at the CALL (`ra_coalesce_graph` and
`ra_call_deferred_param_conflict` do).

## Regression lock

None.

## Likely fix

In both walks, at a FUNCCALL mark the VAR sources of its PARAMs live.
