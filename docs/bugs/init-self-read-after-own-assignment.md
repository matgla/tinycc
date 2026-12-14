# -Wuninitialized reports `int x = (x = v, x + 1);`: a read after an assignment to x in its own initializer

**Status:** open · **Severity:** false diagnostic (-Wuninitialized, every level) · **Found:** 2026-12-08 (Sonnet review of `init_self_read`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The own-initializer read check reports every read of the variable while its initializer is parsed. It never
notices a write to the variable earlier in the same expression, so a read that the assignment already
initialized is reported as uninitialized.

## Reproducer

`out/a1.c` (`// diag: -Wuninitialized`), function `f`:

```c
// diag: -Wuninitialized
__attribute__((noinline)) int f(int v)
{
  int x = (x = v, x + 1);   /* defined: x is assigned before the comma's sequence point */
  return x;
}
```

| | diagnostic |
|---|---|
| gcc, clang (-Wall -Wextra -Wuninitialized, -O2) | none |
| tcc -O0, -O1, -O2, -Os | `5: warning: 'x' is used uninitialized: read in its own initializer` |

Judge verdict `o0`.

## Root cause

Pass: none (front end, every level). `source/frontend/gen/init/initializer.c: init_self_ir` (lines 266-283):
the read test at 269-274 looks only at `src1`/`src2`; an instruction whose `dest` is the variable (the store of
`x = v`) is not looked at, so `init_self_on` stays set and the later read of `x` in `x + 1` calls
`init_self_read` (line 273). `init_self_value` (286-290) has the same gap for a final value. (Which of the two
fires here was not traced: inference.)

Missing condition: a store to the variable (or to its recorded range) inside the initializer expression ends
the "not yet initialized" state for the range written (for a scalar: switch the check off).

## Regression lock

none

## Likely fix

In `init_self_ir`, when `dest` is an lvalue for which `init_self_lvalue(dest)` holds (a write), set
`init_self_on = 0` for a scalar (or stop reporting reads of the written range for an aggregate).

**Fix complexity:** S
