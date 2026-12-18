## `ra_repair_incomplete_calls`

- hash: 8c73e8e2eb
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Replaces a `FUNCCALLVAL`/`FUNCCALLVOID` with `argc > 0` and all earlier matching `FUNCPARAMVAL`/`FUNCPARAMVOID` instructions for its `call_id` by `NOP` when fewer than `argc` matching `FUNCPARAMVAL` instructions precede it.

**Needs.**
1. Every live call with `argc > 0` has at least `argc` `FUNCPARAMVAL` instructions with matching `call_id` at indices `< i` (no pass moves a param to `j > i` or drops a param of a live call without decrementing `argc`).
2. `call_id` is unique across calls in the function (not duplicated by unrolling/inlining and not wrapped mod 65536 at 65536+ calls), so scanning `j < i` cannot count another call's params and NOPing `j < i` cannot delete an earlier live call's params.
3. Whenever `found < argc`, the call is genuinely unreachable/dead (its side effects are dead and any `FUNCCALLVAL` destination vreg has no live reader).
4. `cs2` and `ps2` hold `IROP_TAG_IMM32` payloads whenever they are not `IROP_NONE`.
5. `found` is not inflated to `>= argc` for an incomplete call by duplicate `FUNCPARAMVAL`s sharing a `param_idx`.

**Checked by.**
1. **NOTHING** (relies on front-end call emission order and optimizer invariants).
2. **NOTHING** (lines `44, 53` compare 16-bit `TCCIR_DECODE_CALL_ID` across all `j < i`).
3. **NOTHING** (lines `47-55` unconditionally NOP `cq` and matching params without checking liveness or CFG reachability).
4. `34, 43, 52` check `irop_is_none` only (not `irop_get_tag == IROP_TAG_IMM32`).
5. **NOTHING** (line `44` increments `found++` without tracking distinct `param_idx` bits).

**Tried.**
- `p4_incomplete_calls.c`, `p12_calls_pcc_attack.c`, `p17_calls_empty_multi.c` (all `same`): tested calls after dead `noreturn`/return fall-throughs, unrolled call loops, `struct empty_s {}` arguments, and `if_convert` on conditional calls; `found < argc` (lines `47-55`) never triggered from C.

**Open.**
Lines `47-55` did not run on any C program tested; no pass in the tested pipelines left a call with `found < argc` by `regalloc_entry.c:3732`.
