# known_bits forwards a stored constant over a call that gets `&a[3] - k` in a VAR

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (side finding while reviewing dead_local_slot) · **Reported by:** claude-sonnet-5-5

## Summary
kb_dest_track_var_addr (source/opt/flat/scalar/known_bits.c ~902-920) keeps the stack-address fact of a VAR only for
`ASSIGN/LEA Addr[StackLoc]`; for `V1 <-- V0 SUB T0` it clears it (else branch). kb_call_exposes_stack_addr (237) then finds
no stack address in the call's argument V1 and the cached `StackLoc[-28] = 1` survives the call.

## Reproducer
`out/b2.c` (judge: hit, expected 0, O1/O2/Os print 3); `out/a1.c` is the same with a return value (expected 0, got 1):
```c
int a[8]; a[0] = 1; ...; a[7] = 8;
int *p = &a[3]; int *q = p - k;   /* k = 1 */
memset(q, 0, n);                  /* n = 8: clears a[2] */
*dst = a[2];                      /* load replaced by #3 after known_bits */
```
IR: `T2 <-- StackLoc[-28] [LOAD]` becomes an ASSIGN of the constant after the pass `known_bits`. With known_bits disabled the
program is still wrong: another forwarder (the load is gone after `sra`) does the same; not identified.

## Root cause
known_bits.c: kb_dest_track_var_addr. Missing condition: a VAR derived from a tracked address by ADD/SUB (any delta) is still a
stack pointer for the call-exposure test.

## Regression lock
none.

## Likely fix
Mark such a VAR as "points into the frame" (without exact offset) and treat it as exposing in kb_call_exposes_stack_addr.

**Fix complexity:** M
