# A `?:` of two errors is an int, so `return` hands it back as a success value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_return_stmt`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`return c ? a : b;` (a, b errors or `error.X` constants) in a `!T` function is a normal exit with the error number as
the payload: the caller's `try`/`catch` sees success and the `errdefer`s do not run. No diagnostic. `!int r = c ? a : b;`
does the same.

## Reproducer
```c
#pragma yasc
#include <stdio.h>
error E { A = 2, B = 3 };
static __attribute__((noinline)) !int pick(int c, error E a, error E b)
{
  errdefer printf("");
  return c ? a : b;
}
int main(void)
{
  for (int c = 1; c >= 0; c--)
  {
    !int r = pick(c, error.A, error.B);
    int bad = 0;
    int v = r catch |e| (bad = 1, (int)e);
    printf("%s %d\n", bad ? "err" : "value", v);
  }
  return 0;
}
```
| | output |
|---|---|
| expected (`// expect:` lines; hosts cannot compile yasc) | `err 2` / `err 3` |
| tcc -O0, -O1, -O2, -Os | `value 2` / `value 3` |

Judge verdict `o0`; the other levels were run on QEMU (mps2-an505, `tcc_run`) and print the same. Programs: out/d.c
(variables, this one), out/c.c (`c ? error.A : error.B`), out/h.c (`!int r = c ? a : b;` then `return r;`), and the
`tern` case of out/a.c; all `o0`, all levels alike.

Related, seen as a compile error only: `error E x; x = c ? error.A : error.B;` is rejected with "an int is not an error: use error_from()" (checked with armv8m-tcc -O0).

## Root cause
Pass: none (front end, every level).
`source/frontend/gen/type/compare.c: combine_types` (line 715) starts with `type.ref = NULL` and its last integer branch
sets only `type.t = combine_std_integer_type(t1, t2)`, so two error-set operands give a plain int.
`yasc_return_stmt` (`source/frontend/gen/expr/yasc_errors.c:752`) then fails `type_is_errset` and takes the value path
(lines 758-764). The conversion to `!T` near line 516-526 has the same test.
That the `?:` result is no longer an error set is shown by the runs (the value path is taken); that it is lost in
`combine_types` is read from the source (inference).

Missing condition: the result of `?:` whose both arms are errors must still be an error type.

## Regression lock
None.

## Likely fix
In `combine_types` for `op == '?'`: if both operands satisfy `type_is_errset`, return an error-set type (the same set if
equal, else `error`). Mixed error/int arms should probably be diagnosed in a `!T` context.

**Fix complexity:** S
