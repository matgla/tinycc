# A GNU range designator followed by another designator (`[0 ... 3].b = v`) is rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `decl_designator`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
gcc and clang accept a range designator that is not the last designator of the list (`[a ... b].member = v`,
`[a ... b][i] = v`) and initialize that subobject of every element in the range. tcc stops with "expression expected
before '.'" (or `'['`), in static and automatic initializers alike.

## Reproducer
`out/g.c`:
```c
#include <stdio.h>
struct P { int a, b; };
__attribute__((noinline)) void run(int v) {
  struct P p[4] = { [0 ... 3].b = v };
  for (int i = 0; i < 4; i++) { printf("%d\n", p[i].a); printf("%d\n", p[i].b); }
}
int main(void) { run(7); return 0; }
```

| | output |
|---|---|
| gcc -O2, clang -O2 | `0 7` four times |
| tcc -O0 (judge `error`) | `g.c:4: error: expression expected before '.'` |

Static storage and a nested array index fail the same way:
```c
struct P { int a, b; };
static struct P q[3] = { [0 ... 2].b = 5 };   /* error: expression expected before '.' */
int m[2][3] = { [0 ... 1][1] = 9 };           /* error: expression expected before '[' */
```
(gcc prints `5 5 0` / `9 0` for `q[0].b q[2].b q[1].a` / `m[1][1] m[0][0]`.)

## Root cause
Pass: none (front end).
source/frontend/gen/init/initializer.c: decl_designator, line 839: `while (nb_elems == 1 && (tok == '[' || tok == '.'))`
ends the designator loop once a range has set `nb_elems > 1` (comment at 838: "we only support ranges for last
designator"). The remaining `.b` is then parsed as the initializer expression.

Missing condition: a range designator may be followed by further designators; each element of the range gets the
designated subobject.

## Regression lock
none

## Likely fix
Keep parsing designators after a range, remembering the range's element type, first offset, element size and count;
initialize the subobject once at the first element and copy only the designated subobject (its offset within the element
and its size) to the other elements, in the section (`init_putv` of a struct of that size) and on the stack (`vstore`),
and delete earlier relocations over that subobject in every element.

**Fix complexity:** M
