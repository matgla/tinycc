# -Wcast-qual: adding const to an array's element type is reported as an unsafe intermediate pointer

**Status:** open · **Severity:** false diagnostic (wrong warning, -Wcast-qual) · **Found:** 2026-12-09 (Sonnet review of `cast_qual_check`, judge "o0") · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`(const char (*)[4])p` with `char (*p)[4]` gets "to be safe all intermediate pointers in cast ... must be 'const' qualified". gcc and clang are silent: the array is not a pointer level, so there is no intermediate pointer that could be stored through.

## Reproducer
out/cq_array_false.c (`// diag: -Wcast-qual`):
```c
__attribute__((noinline)) int f(char (*a4)[4]) {
  return (int)(intptr_t)(const char (*)[4])a4;
}
```
| compiler | `-Wcast-qual` output |
|---|---|
| gcc, clang (hosts) | nothing |
| tcc -O0, -O1, -O2, -Os | `5: warning: to be safe all intermediate pointers in cast from 'char (*)[4]' to 'const char (*)[4]' must be 'const' qualified` |

The same false warning is line 13 of out/a1.c (the only line where tcc and the hosts differ there).

## Root cause
source/frontend/gen/type/assign_check.c: cast_qual_check, lines 588-602. The walk goes down with `(t->t & VT_BTYPE) == VT_PTR`; an array type is VT_PTR|VT_ARRAY, so the array counts as level 1 with `all_const` already 0 from level 0 (the pointer to the array is not const). Level 1 then sees const added on the element type and warns. (Read from the source and the warning's text, which is the line-592 message; a front-end check, so no pass to disable.)

Missing condition: a level whose type has VT_ARRAY is not a pointer level: the `lvl && !all_const` test (line 588) must not fire when t1 or t2 is an array (the loop should also keep `all_const` unchanged across an array step).

## Regression lock
none.

## Likely fix
In the loop, skip the line-588 test when `(t1->t | t2->t) & VT_ARRAY`, and do not clear `all_const` for the array step.

**Fix complexity:** S
