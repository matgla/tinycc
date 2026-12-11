# `_Pragma("pack(push, 1)")` inside a saved function body corrupts the pack stack: `#pragma pack(pop)` at file scope underflows at -O1/-O2/-Os

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

A valid C program containing a `_Pragma("pack(push, 1)")` operator inside a function body compiles and prints the correct `8 8 5` with gcc, clang (ASan/UBSan) and `tcc -O0`, but `tcc -O1`, `-O2` and `-Os` reject it with `out of pack stack` followed by `unknown type size`. The defect is in the preprocessor's saved-body / deferred-pack handling in `next()`: a `_Pragma` pack action inside a body saved as tokens is not put through the same deferral discipline as a `#pragma pack` `TOK_PACK_REPLAY` marker, so the pack stack is left unbalanced and the file-scope `#pragma pack(pop)` that follows the function underflows.

No IR pass is involved: the failure happens before any IR is built, `irexec` reports no pass, the IR dumps are empty, and every gated pass can be disabled without effect.

## Reproducer

`r1_2.c`:

```c
// target: next - condition 3 - _Pragma inside a saved body must obey the same deferral as a #pragma pack marker
#include <stdio.h>

struct Pre { int a; signed char b; };

int bump(int x)
{
    _Pragma("pack(push, 1)")
    return x + 2;
}

#pragma pack(pop)

struct Post { int a; signed char b; };

int main(void)
{
    printf("%d %d %d\n", (int)sizeof(struct Pre), (int)sizeof(struct Post), bump(3));
    return 0;
}
```

- Correct output (gcc, clang ASan/UBSan, `tcc -O0`): `8 8 5`
- Wrong: `tcc -O1`, `-O2`, `-Os` → compile error:

```
r1_2.c:14: error: out of pack stack
r1_2.c:18: error: unknown type size
```

The other hits of the loop (`r1_1.c`, `r1_5.c`, `r2_2.c`, `r1_6.c`) all give the same `compile error` at O1/O2/Os.

IR seen/left by the pass: none. The front-end IR dump is `(none)`, the IR after the blamed pass is `(none)`, and `-dump-ir-passes` shows the suspect pass changed nothing visible / has no dump — the program never reaches IR generation.

Passes disabled (`TCC_DISABLE_PASS`):

- `tccpp` → still `compile error`
- `ra:tccpp` → still `compile error`
- `ssa:tccpp` → still `compile error`
- `flat:tccpp` → still `compile error`
- every gated pass → still `compile error`

No pass name makes -O1 correct; the defect is in the front end, which cannot be turned off.

## Root cause

`source/frontend/tccpp.c:next()` at the `TOK__Pragma` branch (lines 8458–8461) and in `handle_pragma_operator()` (lines 8218–8304). A `#pragma pack` marker inside a saved body is captured into `pp_pragma_capture` as a `TOK_PACK_REPLAY` token (the `TOK_PACK_REPLAY` branch, lines 8335–8356, and `tcc_lex_error_deferred()` in `recover.c:669`), but a `_Pragma` pack action is processed immediately by `handle_pragma_operator()` → `pragma_parse()` and is not deferred with the saved body, so the pack push is not in effect where the file-scope `#pragma pack(pop)` runs and the stack underflows.

Missing condition: while a body is being saved or replayed (`pp_pragma_capture` / `save_body_jmp` active), a `_Pragma` whose operand carries a state-changing action (`pack`, `FP_CONTRACT`, a dialect marker) must be captured into the saved token stream as a `TOK_PACK_REPLAY` marker (or have its action isolated and restored at the body boundary) exactly like a `#pragma pack` directive, instead of being applied immediately.

What is not shown and must be checked: the code that creates the `TOK_PACK_REPLAY` `PACK_PUSH`/`PACK_POP` markers and the code inside `pragma_parse()` that applies a pack action — neither is in the provided pack. The evidence shows the underflow happens (the `out of pack stack` error), but the deciding fact — whether `pragma_parse()` consults `pp_pragma_capture` and defers a pack action, and exactly which pop underflows (`pp_apply_pack_replay()` `TCC_PCH_REPLAY_PACK_POP` at tccpp.c:3278–3281, or the direct pack parser) — lies in that unshown code. It must be confirmed there rather than guessed.

The reviewer's analysis is only partly correct for this program. Its "Round-2" claim that `r1_2.c` "did not reach the `TCC_PACK_REPLAY` branch" because "the pragma was outside the saved function body" is contradicted by the source: the `_Pragma("pack(push, 1)")` is inside `bump()`'s body (only the matching `#pragma pack(pop)` is outside), and the -O1 failure shows the in-body `_Pragma` is mishandled. The reviewer's confirmed miscompiles (`r1_4.c`, `r2_1.c`, `sizeof(struct After) = 6`) are not the evidence for this report — the outputs for the listed hits are `compile error`, not a wrong size — so Path 1's "leaks into a later global struct" reading does not describe `r1_2.c`. The reviewer's Path 2 (`_Pragma` bypasses deferred-action handling) is the hypothesis that matches, but its reproducer (`r2_1.c`) is not the program under report.

## Regression lock

None.

## Likely fix

1. In `next()` (or `handle_pragma_operator()`), when a `_Pragma` with a state-changing operand is recognized while `pp_pragma_capture` is active, append the corresponding `TOK_PACK_REPLAY` marker to the capture stream (the same path a `#pragma pack` marker takes at lines 8341–8348) instead of applying it now. Cost: moderate — the `_Pragma` operand must be classified into marker kinds, and the immediate-apply path kept for non-saved parsing.
2. Alternatively, scope the pack/dialect state around a saved body: save `s1->pack_stack_ptr` (and the other state `pp_apply_pack_replay()` mutates) at body capture and restore it at body end, so an in-body action cannot escape. Cost: smaller, but it changes semantics if the action is meant to survive into the replayed body, so it needs care.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

- The source of `pragma_parse()` and the `#pragma pack` marker-creation code (where `TOK_PACK_REPLAY` `PACK_PUSH`/`PACK_POP` tokens are added to `pp_pragma_capture`) — not in the provided pack. Needed to confirm whether `pragma_parse()` defers a pack action when `pp_pragma_capture` is set and which pop underflows. The `-dump-ir-passes=all` / `irexec` tools do not help here because the program fails before IR generation (dumps are `(none)`, irexec names no pass); only reading that front-end code (or an instrumented build) would give it.
- The `-O0` build log. The tool-error excerpt is from an `off0/build1` target, yet the judge records `tcc -O0` as correct (`8 8 5`); the judge's per-level logs would reconcile which configuration emitted `out of pack stack`.

## Full program

```c
// target: next - condition 3 - _Pragma inside a saved body must obey the same deferral as a #pragma pack marker
#include <stdio.h>

struct Pre { int a; signed char b; };

int bump(int x)
{
    _Pragma("pack(push, 1)")
    return x + 2;
}

#pragma pack(pop)

struct Post { int a; signed char b; };

int main(void)
{
    printf("%d %d %d\n", (int)sizeof(struct Pre), (int)sizeof(struct Post), bump(3));
    return 0;
}
```
