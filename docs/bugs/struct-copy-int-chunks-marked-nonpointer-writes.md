# A struct copy split into int chunks is marked as a non-pointer write, so ssa:licm_field_ptr hoists a pointer load over it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `small_copy_lval`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Inline aggregate copies emit `LOAD`/`STORE` chunks typed `int` / `unsigned short` / `unsigned char`, whatever the
members are. `tcc_ir_put` (`ir_put_alias_mark_dest` -> `ir_put_lvalue_writes_nonpointer`, source/ir/gen/put.c) takes an
`int` lvalue store without `union_member` as a write of a non-pointer object and sets `IROP_AUX_ALIAS_PTR`.
`ssa:licm_field_ptr` then keeps a load of a pointer object invariant across the copy, although the copy rewrites that
pointer (a struct whose first member is `int *`).

## Reproducer
`out/e1.c` (copy of a local to a global, 8 bytes, through `small_copy_lval`):

```c
#include <stdio.h>
struct S { int *p; int n; };
struct S g;
__attribute__((noinline)) int f(int **pp, int *x, int *y, int n)
{
  int sum = 0;
  for (int i = 0; i < n; i++) {
    struct S s;
    s.p = (i & 1) ? y : x;
    s.n = i;
    g = s;
    sum = sum * 10 + **pp;
  }
  return sum;
}
int main(void)
{
  int a = 1, b = 2, c = 3;
  g.p = &a;
  printf("%d\n", f(&g.p, &b, &c, 4));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2323` |
| tcc -O0 | `2323` |
| tcc -O1, -O2, -Os | `1111` |
| tcc -O2, `TCC_DISABLE_PASS=ssa:licm_field_ptr` | `2323` |

`out/b1.c` (`g = h[i & 3]`, want `2341`) also goes through `small_copy_lval`: judge `hit` (`1111` at -O1/-O2/-Os),
right with `ssa:licm_field_ptr` off. Judged with `-fno-strict-aliasing` (pragma), both e1 and b1 run 12 of the 29
lines of `small_copy_lval` and are `same`.

The other copy emitters have the same fault. These programs are `hit` (`1111` at -O1/-O2/-Os) and right with
`ssa:licm_field_ptr` off, but do not reach `small_copy_lval` (their `-fno-strict-aliasing` forms run 0 of its lines):
- `out/a1.c`: `*d = s[i]` through pointers, want `1234`
- `out/a2.c`: `g = s[i]`, want `2341`
- `out/d1.c`: global to global, want `2323`

Runs on QEMU (mps2-an505, the judge's `tcc_run`).

## Root cause
Pass: `ssa:licm_field_ptr` (shown by `TCC_DISABLE_PASS`), acting on a wrong alias mark.
- source/frontend/gen/store/struct_copy.c:382 (`small_copy_lval`, `v.type = ct`): the chunk lvalue carries the
  integer chunk type and no `union_member`.
- source/ir/gen/put.c:117-125 (`ir_put_lvalue_writes_nonpointer`) and 135-141 (`ir_put_alias_mark_dest`) mark such a
  store `IROP_AUX_ALIAS_PTR` unless `union_member` is set or `-fno-strict-aliasing` is on.
- The same lvalue construction is in `ir_emit_struct_unit_copy` (struct_copy.c:213-243) and in the word-copy paths of
  source/frontend/gen/store/vstore.c (`word_type`, 709-737, 1011-1039, 1095-1189); a1/a2/d1 go through one of these
  (which one was not traced). That the mark is what licm_field_ptr trusts is read from the source; the IR mark was
  not dumped.

Missing condition: a chunk store of an aggregate copy must not carry `IROP_AUX_ALIAS_PTR`, because its bytes may belong
to a pointer member.

Related, not the same producer: docs/bugs/anon-union-member-not-marked-union.md (missing `union_member` on an anonymous
union member, same mark).

## Regression lock
none

## Likely fix
Set `union_member = 1` (or a dedicated "no alias class" flag) on every lvalue an aggregate copy builds:
`small_copy_lval`, `ir_emit_struct_unit_copy` and the word-copy paths of `vstore`; one helper for the chunk lvalue
would cover them all.

**Fix complexity:** M
