# `&(ca[2])` in a static initializer is the address of `ca[0]`

**Status:** open · **Severity:** correctness (wrong code at every level, -O0 included) · **Found:** 2026-12-08 (Sonnet review of `indir`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a static initializer, a parenthesized subscript or dereference of a const array under `&` loses the element offset.

## Reproducer
`out/paren.c` (also `out/paren2.c`, block-scope statics):

```c
#include <stdio.h>
static const int ca[4] = {10, 20, 30, 40};
static const int *p1 = &(ca[2]);
static const int *p2 = &(*(ca + 3));
__attribute__((noinline)) int rd(const int *p) { return *p; }
int main(void)
{
  printf("%d\n", rd(p1));
  printf("%d\n", rd(p2));
  return 0;
}
```

| build | `paren.c` | `paren2.c` |
|---|---|---|
| gcc, clang | `30` `40` | `20` `30` `6` |
| tcc -O0, -O1 | `10` `10` | `10` `10` `6` |

Judge verdict `o0` for both; -O1 run on QEMU with `tcc_run`.  The bytes come from the static initializer, so every
level is affected.  (`&(cs[2].b)` in `paren2.c` is right: a struct element is not folded.)

## Root cause
Pass: none (front end). `source/frontend/gen/expr/indir.c:107` (`indir`), with `source/frontend/gen/expr/unary.c:1319-1322`
(`unary`) and `unary.c:139-145` (`unary_take_address`): `indir_keep_lvalue` is set only for the `unary()` that directly
follows `&`; the `(` case (line 1452, `unary_paren` at line 325) parses a nested expression whose `unary()` gets 0.  So, in a static
initializer (nocode_wanted), `indir` folds the element to its value and keeps only `vtop->sym`; `unary_take_address`
then rebuilds the lvalue as `VT_LVAL | VT_CONST | VT_SYM` with `c.i = 0`, dropping the element offset.  (Mechanism read
from the code; consistent with both outputs being element 0.)

Missing condition: the lvalue must not be folded when it can still be the operand of `&`, parentheses included.

## Regression lock
none

## Likely fix
Keep the flag through parentheses (not into subscripts or other subexpressions), or make the fold reversible by
keeping the offset for `&` to restore.

**Fix complexity:** M

## Second way: `&_Generic(...)` and `&__builtin_choose_expr(...)` (Sonnet review of `unary`, 2026-12-08)

**Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The same flag (`indir_keep_lvalue`, set at `unary.c:1319-1322` only for the `unary()` directly after `&`) is lost when
the operand of `&` is the selected expression of `_Generic` (`primary.c:1990`, `unary_generic`) or of
`__builtin_choose_expr` (`primary.c:612`): both parse it as a nested expression. A fix that only carries the flag
through parentheses leaves these two; keeping the element offset in the folded value fixes all three.

`out/b.c`:

```c
#include <stdio.h>
static const int ca[4] = {10, 20, 30, 40};
static const int *p1 = &__extension__ ca[2];
static const int *p2 = &_Generic(0, int: ca[3]);
static const int *p3 = &__builtin_choose_expr(1, ca[1], ca[0]);
int main(void) {
  printf("%d\n", *p1);
  printf("%d\n", *p2);
  printf("%d\n", *p3);
  printf("%d\n", (int)(&__extension__ ca[2] - ca));
  printf("%d\n", (int)(&_Generic(0, int: ca[3]) - ca));
  return 0;
}
```

| build | output |
|---|---|
| gcc, clang | `30` `40` `20` `2` `3` |
| tcc -O0, -O1, -O2 | `30` `10` `10` `2` `3` |

Judge verdict `o0`; -O1/-O2 run on QEMU with `tcc_run`. `__extension__` and the uses inside a function body
(`out/e.c`, judged `same`) are right. Mechanism read from the code, consistent with element 0 being read.

## Second way: `&(a[N])` one past the end traps under -fsanitize=bounds and warns under -Warray-bounds (Sonnet review of `unary`, 2026-12-14)

**Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The same dropped flag: `unary()` copies `unary_addr_operand` into its local `addr_operand` and clears the global
(`unary.c:1325-1328`), so the `unary()` that parses the inside of `&( ... )` (the `'('` case, line 1457, `unary_paren`)
gets `addr_operand == 0`. Besides `indir_keep_lvalue` (the constant fold above), that local also tells the subscript
and `*` checks that one past the end is allowed: `unary_subscript` calls `ubsan_subscript(0)` (line 1194), the
-Warray-bounds warning (line 1234) and the `-Warray-bounds=2` site (`tcc_ir_ab_site_end`, line 1226, read from the
code, not run) fire, and `fe_check_deref_bounds(0)` runs at line 1367 for `&(*(a + N))`. `&a[N]` is right.

`out/endparen.c` (`out/endctl.c` is the same with `&a[n]`: judged "same", prints `10` at every level):

```c
// flags: -fsanitize=bounds
#include <stdio.h>
static int a[4] = { 1, 2, 3, 4 };
__attribute__((noinline)) int sum(int n)
{
  int *p, *end = &(a[n]);
  int s = 0;
  for (p = a; p < end; p++)
    s += *p;
  return s;
}
int main(void) { printf("%d\n", sum(4)); return 0; }
```

| build | result |
|---|---|
| gcc, clang | rc 0, `10` |
| tcc -O0, -O1, -O2, -Os | rc 1, no output (bounds trap, UDF HardFault) |

`out/warnparen.c` (`// diag: -Warray-bounds`): `return &(a[4]);` and `return &(*(a + 4));` each give
`array subscript 4 is above array bounds of 'int[4]'`; `return &a[4];` gives none. Judge verdict `o0` for both programs.

So a fix that only keeps the element offset in the folded value (the alternative above) leaves this one: the flag
itself must reach the `unary()` that parses the whole parenthesized operand (not `&(a[n] + 0)` or `&(x, a[n])`). (Postfix operators after the `)`, as in
`&(a)[4]`, run in the outer `unary()`, whose `addr_operand` is still set; from the code, not run.)
