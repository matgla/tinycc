# -Wdangling-pointer: a pointer to a block-scope scalar used after its block is not reported

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `lt_block_scope_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`lt_block_scope_check` (source/ir/lifetime.c) reports `'p' points into 'a', whose scope has ended` when a pointer to
an array or struct declared in an inner block is used after the block. For a scalar (`int x`) declared there, whose
address is taken, nothing is said at any level. gcc -O2 -Wdangling-pointer=2 reports both forms.

## Reproducer
```c
// diag: -Wdangling-pointer
#include <stdio.h>
__attribute__((noinline)) int f(int c)
{
  int gz = 1; int *p = &gz;
  {
    int x = c;
    p = &x;
    printf("%d\n", *p);
  }
  return *p; // expect-warning: scope has ended
}
int main(void) { printf("%d\n", f(3)); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -c`:

| | line 11 |
|---|---|
| expected (gcc -O2 -Wdangling-pointer=2: `using dangling pointer 'p' to 'x'`) | warning |
| tcc -O0, -O1, -O2, -Os | no output |

The judge's verdict is `o0`. The same holds for the pointer used under a condition (`if (c) { int x = c; p = &x; }
return g(p);`, gcc: "may be used") and in a loop body (`for (...) { int x = c + i; p = &x; } return *p;`). Control:
the same program with `int a[4]` (`p = &a[i + 1]`) or `struct { int a; } s` (`p = &s.a`) gets the warning at every
level.

## Root cause
Pass: none (diagnostic, -Wdangling-pointer).
- source/frontend/gen/sym/symtab.c:1507-1509: `tcc_ir_dp_add_frame_name` (the objects the check follows) is called
  only for `vreg < 0` locals that are arrays or structs. A scalar has a vreg, so it is never in `ir->dp_fnames`.
- source/ir/lifetime.c:9093-9099: `lt_block_scope_check` takes only frame objects (`ir->frame_objs`) whose offset is in
  `dp_fnames`; with `name == 0` it skips the object. The scope range it uses comes from `tcc_ir_frame_scope_block`
  (source/ir/frame.c:275), which also covers frame objects only.
Missing condition: every local whose address is taken and whose block ends before the function does must be in the
set the check follows, scalars included, with the range of its block.

## Regression lock
none

## Likely fix
Register address-taken block-scope scalars too: when such a scalar ends up in a frame slot, name it with
`tcc_ir_dp_add_frame_name` and give it the block's range as `tcc_ir_frame_scope_block` does for aggregates; or give
the check a vreg-based case (`&Vn` of a block-scoped variable, with that variable's scope range). Related, a different
check: docs/bugs/yasc-view-of-ended-block-accepted.md (the yasc borrow checker accepts the same shape; it also notes
that scalars lack a scope range).

**Fix complexity:** M
