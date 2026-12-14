# IV strength reduction treats an address-taken PARAM as an invariant register trip limit and replaces the counter test with a pointer/end test

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`walk_with_shortening_limit()` takes the address of the `int n` parameter, passes it to a `noinline` call inside the loop, and that call does `*p = *p - 1`, so the trip limit `n` changes every iteration. `tcc -O2`/`-Os` print `15` (the loop always runs 5 times); gcc, clang (ASan/UBSan) and `tcc -O0` print `6`.

irexec blames `ssa:iv_strength_reduction`, and the IR before/after that pass shows exactly the wrong step: the pass builds the end pointer `T6 = a + (n << 2)` once in the preheader from the *initial* `n`, and replaces the counter test `CMP V2,P0 / JMP exit` with a walked-pointer test `CMP T5,T6 / JMP exit ">=U"`. The `CALL shorten_limit(&n)` survives in the loop, but nothing reads `P0` again, so the shortening is invisible to the loop.

`sr_iv_cmp_jumpif` accepts this test because the register limit passes `iv_limit_reg_invariant`, which is only a scan for *defining instructions* of the limit vreg plus an address-taken rejection that is gated on the vreg being a VAR. A PARAM has no def in the loop and is not type-checked for address-takenness, so it is reported invariant.

The reviewer's analysis offered seven paths; only Path 2 (address-taken PARAM trip limit) is supported by the code and the IR. Paths 1, 4, 5 (hidden entry via computed goto / `asm goto` / `setjmp`), Path 3 (early exit and end-pointer overflow — the shape of the open report `ivsr-register-limit-early-exit.md`), Path 6 (wrong signedness after `sr_swap_cond`; the swapped test in the after-IR compares two pointers unsigned, which is fine) and Path 7 (partial-insertion index shift) are not present in this program or its IR, and this hit is therefore **not** a duplicate of `ivsr-register-limit-early-exit.md` (no early exit, no overflow, no wrap).

## Reproducer

`r2_2.c` (full source in `## Full program`). `-O2` and `-Os`; `-O0` is correct, so this is not an `o0` verdict. `-O1` was not measured (see `## Missing evidence`).

| build | output |
|---|---|
| gcc, clang -O2, clang ASan/UBSan, **tcc -O0** | `6` (correct: 1+2+3, `n` shrinks 5→4→3→2) |
| **tcc -O2** | `15` (wrong: always 1+2+3+4+5) |
| **tcc -Os** | `15` (wrong) |

irexec (`TCC_IR_EXEC=N`, first differing pass):

```
r2_2.c:walk_with_shortening_limit: after ssa:iv_strength_reduction:
  input 1: event 1 is call shorten_limit, was return   (at 14)
```

IR the pass sees (from `-dump-ir-passes=all`, `=== before ssa:iv_strength_reduction (after ssa:vectorize) ===`; the address-of the limit is at index 1 and is kept by the pass):

```
0001: V1 <-- &P0                      ; &n, passed to the call below
0002: V2 <-- #0 [ASSIGN]              ; i = 0
0003: CMP V2,P0                       ; i vs n  (P0 = PARAM n, a register limit)
0004: JMP to 14  if ">=S"
0005: T4 <-- P1 LOAD_INDEXED V2       ; a[i]
0006: V0 <-- V0 ADD T4
0007: PARAM0[call_0] V1
0008: CALL GlobalSym(1601) CALL #1    ; shorten_limit(&n) -> *p = *p - 1
0009: T0 <-- V2 [ASSIGN]
0010: V2 <-- T0 ADD #1                ; i++
0011: JMP to 3
```

What the pass leaves (`=== after ssa:iv_strength_reduction ===`):

```
0001: V1 <-- &P0
0003: T5 <-- P1 [ASSIGN]              ; ptr = a
0004: T7 <-- P0 SHL #2
0005: T6 <-- T5 ADD T7                ; end = a + n*4, computed ONCE from the initial n
0006: CMP P0,#0
0007: JMP to 21  if "<=S"             ; zero-trip guard
0008: CMP T5,T6                       ; counter test replaced by pointer test
0009: JMP to 21  if ">=U"
0010: T4 <-- T5***DEREF*** [LOAD]
0012: V0 <-- V0 ADD T4
0013: PARAM0[call_0] V1
0014: CALL GlobalSym(1601) CALL #1    ; still decrements n, but n is never read again
0017: T5 <-- T5 ADD #4
0018: JMP to 8
```

The `CMP V2,P0` against the live `n` is gone; the loop now walks 5 elements because the end pointer was frozen at entry.

Pass-disabled runs (all at `-O2`):

- `TCC_DISABLE_PASS=ssa:iv_strength_reduction` → `6` (correct). This is the pass name the pass asks for; it is the one that makes `-O2` correct.
- `TCC_DISABLE_PASS=iv_strength_reduction` → `15` (still wrong; the unqualified name is not the gated one).
- `TCC_DISABLE_PASS=ra:iv_strength_reduction` → `15` (still wrong).
- `TCC_DISABLE_PASS=flat:iv_strength_reduction` → `15` (still wrong).
- `TCC_DISABLE_PASS=<every gated pass>` → `268452474`; not informative (the whole `-O` pipeline is off), and not used as evidence.

## Root cause

`source/opt/flat/loop/iv_analysis.c:iv_limit_reg_invariant` (line 324; the gate at lines 331-334), reached from `source/opt/flat/loop/iv_strength_reduction.c:sr_iv_cmp_jumpif` lines 632-633, which accepts a `CMP iv, R` test only if `iv_limit_reg_invariant` says `R` is a loop-invariant register limit.

`iv_limit_reg_invariant` proves invariance two ways only: (a) reject if the vreg's address is taken — but that test is inside `if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR && ...)`, so a `TCCIR_VREG_TYPE_PARAM` limit skips it; (b) scan the loop range for an instruction whose destination defines the vreg — `P0` has no def in the loop, so the scan passes. The function's own comment states the premise ("nothing in LOOP defines [it] and whose address is never taken (so neither a store nor a call reaches it)"), and the program breaks the second half: `V1 <-- &P0` plus `CALL GlobalSym` writes `*p = *p - 1` through that address. The same fact *is* checked for bases: `sr_memory_base_invariant:197-200` classifies both VAR and PARAM own slots and sets `reads_memory = !vi || vi->addrtaken || vi->is_volatile`. No such check, and no call/memory-write hazard scan (`IR_HZ_CALL`, `IR_HZ_MEM_WRITE`, as used at `iv_strength_reduction.c:206-211`), exists on the limit path.

Missing condition: a register trip limit must be rejected when its PARAM/VAR slot's address is taken (or the loop calls / writes memory at all), and `iv_limit_reg_invariant` applies its address-taken tests only to `TCCIR_VREG_TYPE_VAR`, so an address-taken PARAM with no defining instruction in the loop is reported invariant.

What is not shown and must be checked: whether the address-taken fact for this PARAM is reachable from the limit path at all — the bodies of `tcc_ir_vreg_flag_addrtaken_get` and `ir_opt_vreg_address_taken_between` and the place where the flag is set for a PARAM vreg are not in the pack. `sr_memory_base_invariant` shows the flag is readable for a PARAM via `tcc_ir_get_live_interval(ir, vr)->addrtaken`, which suggests the fact exists, but no dump prints vreg flags, so this is not confirmed. Likewise, the code that builds the end pointer from the limit (`try_eliminate_iv_counter`, cited by the reviewer, body not shown) is not in the pack; the after-IR confirms it ran, its own guards are unverified.

## Regression lock

None.

## Likely fix

1. Mirror the base guard on the limit path: in `iv_limit_reg_invariant` (`iv_analysis.c:331-334`), drop the `TCCIR_VREG_TYPE_VAR`-only gate so both VAR and PARAM limits go through the address-taken queries (or read `tcc_ir_get_live_interval(ir, vr)->addrtaken`, as `sr_memory_base_invariant:200` does for both types). Cost: small and local; conservative — a loop whose limit parameter's address happens to be taken but never written (`for (i = 0; i < n; i++) a[i]` with `&n` stored somewhere) loses the pointer-walk rewrite. Depends on the address-taken flag actually being set for PARAMs (see `## Missing evidence`).
2. Alternatively or additionally, treat a vreg limit like a memory-reading base: scan the loop range for `IR_HZ_CALL | IR_HZ_MEM_WRITE | IR_HZ_DEST_LVAL | ...` (the `writes` mask already used at `iv_strength_reduction.c:206-208`) and reject the register-limit rewrite whenever the loop calls or writes. Cost: covers every way the limit can change, but it kills the rewrite for the common `for (i = 0; i < n; i++) f(a[i])` shape, i.e. a performance regression on the very loops the pass targets.

Not verified (no compiler change made).

**Fix complexity:** S

## Missing evidence

- Whether the PARAM vreg `P0` carries an address-taken mark readable from `iv_limit_reg_invariant` (setter of `tcc_ir_vreg_flag_addrtaken_get`, body of `ir_opt_vreg_address_taken_between`, and the front-end site that records `&n`). Not provided; none of the listed tools dump vreg flags (`--ir-dump` and `-dump-ir-passes` print instruction text only; `TCC_IR_EXEC_DUMP=1` prints the frontend IR and the IR after the failing pass, which is what the dumps above already give).
- Whether `-O1` miscompiles too (only `-O2`/`-Os` were run): the judge (`scripts/review_pipeline.py eval`) covers `-O0/-O1/-O2/-Os` and would settle it.
- Whether `-Os` is fixed by the same single pass: the disable runs were done only at `-O2`; `TCC_DISABLE_PASS=ssa:iv_strength_reduction` at `-Os` would confirm.
- Guards inside `try_eliminate_iv_counter` (end-pointer construction, zero-trip guard, exit-target checks) — not in the pack; would need that function's source, no listed tool gives it.
- `TCC_IR_VERIFY` was not run on this input; it would only speak to well-formedness of the after-IR, which already looks well-formed.

## Full program

```c
// target: sr_iv_cmp_jumpif - condition 3 - register trip limit is a PARAM whose address is taken and changed by a call
#include <stdio.h>

__attribute__((noinline))
void shorten_limit(int *p)
{
  *p = *p - 1;
}

__attribute__((noinline))
int walk_with_shortening_limit(int n, int *a)
{
  int s = 0;
  int *p = &n;
  for (int i = 0; i < n; i++) {
    s += a[i];
    shorten_limit(p);
  }
  return s;
}

int main(void)
{
  int a[16];
  for (int i = 0; i < 16; i++) a[i] = i + 1;
  printf("%d\n", walk_with_shortening_limit(5, a));
  return 0;
}
```
