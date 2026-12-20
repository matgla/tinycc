# `inline_scan_body_features` misses `&&label` after a cast

**Status:** open · **Severity:** correctness (valid program rejected) · **Found:** 2026-12-20 (variant test while fixing const-eval-inline-body-addr-of-label-fails) · **Reported by:** muse-glimmer

**Fix complexity:** M

## Summary
`inline_scan_body_features` decides `&&ident` is the logical-AND operator whenever
the token before `&&` is `)`. A cast is also `)`: in `(void *)(long)&&a` the `&&`
follows the cast's closing paren but takes the address of the label, not a
logical AND. The scan therefore reports `has_addr_of_label == 0` for such a body,
so callers that rely on the scan (the call-site expansion in `builtin/call.c`,
and `try_inline_const_eval` in `inline/const_eval.c`) treat it as an ordinary
body and the forward label ends up used but not defined.

## Reproducer

```c
#include <stdio.h>
static int ret_label(int x) { void *p = x ? (void *)(long)&&a : (void *)(long)&&b; goto *p; a: return 1; b: return 2; }
__attribute__((noinline)) static int w1(void) { return ret_label(1); }
__attribute__((noinline)) static int w0(void) { return ret_label(0); }
int main(void) { printf("%d %d\n", w1(), w0()); return 0; }
```
-O0 prints `1 2`. -O1, -O2, -Os: `error: label 'b' used but not defined`.

## Root cause
`source/frontend/gen/inline/analysis.c: inline_scan_body_features`: the
`is_logical_and` test includes `prev2_tok_val == ')'` unconditionally, with no
distinction between a parenthesised expression and a cast type-name.

## Regression lock
None. `tests/ir_tests/1077_const_eval_inline_cast_addr_of_label.c` (xfail,
registered against this report).

## Likely fix
Distinguish a cast from a parenthesised expression in the scan — e.g. when the
`(` matching the `)` before `&&` encloses only a type name (keywords, qualifiers,
typedef identifiers, `struct`/`enum`/`union` tags) treat the `&&` as
address-of-label; a parenthesised expression keeps the logical-AND reading.
