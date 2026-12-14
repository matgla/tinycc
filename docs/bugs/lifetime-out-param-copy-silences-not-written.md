# -Wlifetime: an `out` pointer parameter copied into a local (`int *q = x;`, `&x`) is no longer checked: "'*x' is not written" is never said, and nothing says the check stopped

**Status:** open · **Severity:** correctness (false negative: missing error, caller reads an unwritten out target) · **Found:** 2026-12-11 (Sonnet review of `lt_exit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`lt_exit` says "'*x' is not written when 'f' returns" for an `out T *x` parameter whose state at the exit has the
not-written bit (source/ir/lifetime.c:5286-5288). When the function copies the parameter (`int *q = x;`,
`int *q = x + 0;`) or takes its address (`int **pp = &x;`), nothing is said on a path that never writes `*x`, not even
that the check no longer follows `x`.

## Reproducer
`out/out-param-copy-silences-not-written.c` (`// diag: -Wlifetime -Wno-missing-prototypes`, `#pragma yasc`):
```c
#pragma yasc
void sink(int *q);
void p_plain(out int *x, int c) { if (c) *x = 1; }                       /* reported */
void p_copy(out int *x, int c)  { int *q = x; sink(q); if (c) *x = 1; }   /* silent */
void p_copy_write(out int *x, int c) { int *q = x; if (c) *q = 5; }       /* silent */
```

| | diagnostics |
|---|---|
| expected | `'*x' is not written` at the end of each of the three functions (lines 8, 15, 21) |
| tcc -O0, -O1, -O2, -Os | only `8: error: '*x' is not written when 'p_plain' returns` |

Also silent: `int *q = x + 0; if (c) *q = 5;`, `int *q = x; q++; if (c) *x = 1;`, `while (c--) *q = c;` through the
copy (`out/c3.c` p1, p2, p4, p5, p6), and `int **pp = &x; if (c) **pp = 3;` (`out/c4.c` q4). A conditional copy
(`int *p = c ? x : y; *p = 1;`, `out/c2.c` o4) is not silent but wrong the other way: `'*x' is not written when 'o4'
returns`, although the `c` path writes `*x` through `p`.

## Root cause
Pass: none (the -Wlifetime check, every level the same).
lifetime.c:6563-6578: a variable whose address escapes in a way the out-parameter scan does not accept is set
`untracked`; the "does not follow" warning (6570-6577) is given only for `LTV_OWNED` variables, so an `out` pointer
is dropped silently, and `lt_exit` skips untracked variables (line 5276) before the out test at 5286.
That a plain copy `q = x` takes this path (and not another one) is an inference from the source: `&x` (c4.c q4)
clearly does; for the copies no debug dump was taken.
Missing condition: an `out` parameter the check stops following must be said (as for owned variables), or writes
through a copy of it must count as writes of `*x`.

## Regression lock
none

## Likely fix
Follow writes through a plain copy of the pointer (the copy holds the same target), and give the "does not follow"
warning for `out` parameters too.

**Fix complexity:** M
