# Assigning to an error-union variable as a statement is rejected as "an error union is discarded"

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-10 (Sonnet review of `yasc_errunion_discarded`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`r = v;` with `r` of type `!int` is documented as allowed (docs/plans/yasc_errors.md: "An error union can only be used by try, catch, return, assignment and initialization of the same type"), and `yasc_verify_errors_assign` converts the value. But an expression statement whose top is that assignment keeps the union type, and the statement-end discard check refuses it. Initialization (`!int r = 1;`) works, assignment does not, for locals and globals.

## Reproducer
out/asg2.c (`#pragma yasc`, expected output `9`):
```c
#pragma yasc
#include <stdio.h>
__attribute__((noinline)) static int f(int v)
{
  !int r = 1;
  r = v;            /* line 7 */
  return r catch 0;
}
int main(void) { printf("%d\n", f(9)); return 0; }
```
| | result |
|---|---|
| stated output (docs/plans/yasc_errors.md allows assignment) | `9` |
| tcc -O0, -O1, -O2, -Os | `asg2.c:7: error: an error union is discarded: use try or catch` |

Judge verdict `error` (tcc -O0); the other levels checked with armv8m-tcc -c (same error). Same for a global
`!int g; g = v;` (out/asg.c, judge `error`) and for an assignment in a comma operand of a for increment
(`for (i = 0; i < v; r = i, i++)`, verifier: same error).

## Root cause
Pass: none (yasc front end check).
source/frontend/gen/stmt/block.c:1607 calls `yasc_verify_discard()` (source/frontend/gen/type/assign_check.c:523-526 -> `yasc_errunion_discarded`, source/frontend/gen/expr/yasc_errors.c:498) on the value of any expression statement. The value of an assignment to a `!T` lvalue still has the union type, so it is treated as a discarded call result.

## Regression lock
none

## Likely fix
Missing condition: the discard check must not fire on the result of an assignment (a store, not a produced value). Skip `yasc_verify_discard` when the statement's top operation was `=` (`expr_eq_assigned`, source/frontend/gen/expr/infix.c:606/736, already records it for -Wparentheses), or give the assignment result no union type once stored. The comma-operand path (a for increment, verified above) needs the same; that it goes through `vpop_discarded` is an inference from the source, not traced.

**Fix complexity:** S
