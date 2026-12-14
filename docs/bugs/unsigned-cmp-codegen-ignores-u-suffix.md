# unsigned_pred(0x80000000u, 3) returns 3 at tcc -O0; no pass is shown to cause it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

The agreeing hosts print `8589934595\n6\n9 0\n`, while tcc prints `3\n6\n9 0\n` at `-O0`. Only the first call is wrong: for `u = 0x80000000u`, it performs the equality add of `3` but omits every add of `u`.

This is an `o0` case: tcc is already wrong at `-O0`, so the judge stops and does not compare `-O1`, `-O2`, or `-Os`. Disabling `lifetime`, `ra:lifetime`, `ssa:lifetime`, `flat:lifetime`, and then every gated pass does not change the wrong `-O0` output. `irexec` names no pass. Therefore the supplied pass code is not the demonstrated cause.

The reviewer’s signedness concern is present in `lt_find_preds`: it rejects floats and structs but not unsigned integers, and `lt_cond_lt` normalizes conditions as signed `local < K`. However, `lt_find_preds` only fills diagnostic predicate arrays; it does not rewrite instructions. That gap cannot explain this executable miscompile on the evidence shown.

## Reproducer

Full source: `r2_2.c`, repeated in `## Full program`.

Commands and results:

```text
gcc -O2 r2_2.c              -> 8589934595 / 6 / 9 0       (correct)
clang -O2 r2_2.c            -> 8589934595 / 6 / 9 0       (correct)
clang ASan+UBSan r2_2.c     -> 8589934595 / 6 / 9 0       (correct)
tcc -O0 r2_2.c              -> 3 / 6 / 9 0                (wrong, exit 0)
tcc -O1/-O2/-Os r2_2.c      -> not compared; judge verdict o0
```

Disabled-pass runs at `-O0`:

```text
TCC_DISABLE_PASS=lifetime                  -> still 3 / 6 / 9 0
TCC_DISABLE_PASS=ra:lifetime               -> still 3 / 6 / 9 0
TCC_DISABLE_PASS=ssa:lifetime              -> still 3 / 6 / 9 0
TCC_DISABLE_PASS=flat:lifetime             -> still 3 / 6 / 9 0
TCC_DISABLE_PASS=<every gated pass>        -> still 3 / 6 / 9 0
```

No pass name is shown to make `-O1` correct; the supplied disabled runs are only `-O0` runs.

Relevant frontend IR for `unsigned_pred`:

```text
0002: CMP V1,P1
0003: JMP to 18  if ">=U"
0008: CMP P0,#-2147483648
0009: JMP to 12  if "<U"
0010: V0 <-- V0 ADD P0
0018: CMP P0,#2147483647
0019: JMP to 21  if "<=U"
0020: V0 <-- V0 ADD P0
0021: CMP P0,#-2147483648
0022: JMP to 24  if "!="
0023: V0 <-- V0 ADD #3
```

For `u = 0x80000000u`, the IR’s unsigned branches would execute the three loop adds of `P0`, the post-loop add of `P0`, and the add of `3`. The wrong executable returns `3`.

The pass evidence contains no blamed IR: `irexec` reports no failing pass, and the `-dump-ir-passes=all` excerpt says the suspect pass changed nothing visible or has no dump.

## Root cause

Not established in the shown code. `source/ir/lifetime.c:lt_find_preds` at lines 6169-6299 collects diagnostic predicates into `c->pr_vreg`, `c->pr_k`, and `c->pr_kind` at lines 6291-6297; it does not rewrite `compact_instructions`. The unsigned-type gap is real at lines 6220-6223, together with the signed normalization in `lt_cond_lt` at lines 5413-5428, but those facts cannot account for an `-O0` executable difference, and disabling `lifetime` and every gated pass leaves the result unchanged.

Missing condition: the frontend lowering or ARM Thumb-2 code generation must preserve the unsigned width and signedness of `CMP P0,#-2147483648` with `"<U"`, `CMP P0,#2147483647` with `"<="U"`, and the following `"!="` reader; that lowering/code-generation code is not shown and must be checked there.

## Regression lock

None. No unit test pins the current wrong behavior.

## Likely fix

1. Trace the `-O0` lowering of the two 32-bit unsigned comparisons, then correct the unsigned immediate/condition handling in the frontend or Thumb-2 backend. Cost: M if isolated; L if a shared immediate materialization or comparison-condition encoder is involved.
2. Add a focused ARM output/unit regression for `unsigned_pred(0x80000000u, 3)` and the `0x7fffffff`/`0x80000000` boundary. Cost: S. This locks the behavior but does not itself fix it.

A signedness guard in `lt_find_preds` may be a separate diagnostics-precision improvement, but it is not a fix for this `-O0` miscompile.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

- Generated ARM Thumb-2 assembly or a code-generation trace for `unsigned_pred` at `-O0`. None of the listed tools dumps backend code: `-dump-ir-passes=all` and `-dump-ir` show IR only, and the judge stops at the `o0` verdict.
- tcc `-O1`, `-O2`, and `-Os` outputs for this program. The judge normally compares them, but its `o0` verdict stops there; no disabled-pass `-O1` run was supplied.
- An `irexec`-compatible reproducer without libc output, run with `TCC_IR_EXEC_DUMP=1`. The current program uses `printf`, and irexec does not cover most of libc, so its `None` result is not a clean frontend validation.
- Operand width/signedness information from the exact lowering path. No supplied dump exposes that metadata; the frontend IR only shows signed-looking immediates with unsigned condition tokens.
- `TCC_IR_VERIFY` would check IR well-formedness, but it would not show the missing signedness-sensitive code-generation decision.

## Full program

```c
// target: lt_find_preds - condition 3 - the pass never checks the operand's signedness or width
// when it records a comparison, so an unsigned value's tests become signed facts
#include <stdio.h>

__attribute__((noinline))
unsigned long unsigned_pred(unsigned u, int n)
{
    unsigned long s = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        if (u >= 0x80000000u)
            s += u;
        else if (u <= 7u)
            s += 1;
        else
            s += 2;
    }
    if (u > 0x7fffffffu)
        s += u;
    if (u == 0x80000000u)
        s += 3;
    if (u < 8u)
        s += 4;
    return s;
}

__attribute__((noinline))
int narrow_pred(signed char c, unsigned char d)
{
    int r = 0;
    if (c < 0)
        r -= 1;
    if (c == -1)
        r -= 2;
    if (d > 200)
        r += 4;
    if (d == 255)
        r += 8;
    if (d < 8)
        r += 16;
    return r;
}

int main(void)
{
    printf("%lu\n", unsigned_pred(0x80000000u, 3));
    printf("%lu\n", unsigned_pred(7u, 2));
    printf("%d %d\n", narrow_pred(-1, 255), narrow_pred(1, 200));
    return 0;
}
```
