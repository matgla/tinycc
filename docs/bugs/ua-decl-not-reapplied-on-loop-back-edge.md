# -Wlifetime: `= undefined` declared at the start of a loop body is not re-declared on the back edge, a read before any write is not reported

**Status:** open · **Severity:** correctness (missing diagnostic: yasc `= undefined` check) · **Found:** 2026-12-09 (Sonnet review of `ua_declare`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The un-aggregate dataflow passes a declaration (`ua_declare`) only along edges whose target starts *after* the
source's start (`lifetime.c:8222-8224`, in `un_agg_check`). A do-while whose body starts with the declaration is one block that is its own
successor: the self/back edge does not re-declare, so the previous iteration's write (`s` bit) reaches the read and
the join `in_s |= es` makes the object "may have a value". The read before any write in each iteration is not reported.

## Reproducer
`out/p1.c` (judge: `o0`, host expects the error at line 11, tcc -O0 prints nothing):
```c
// diag: -Wlifetime
#pragma yasc
volatile int g;
int f(int n);
__attribute__((noinline)) int f(int n)
{
  do
  {
    char b[4] = undefined;
    g = b[0]; // expect-error: read before anything is written
    b[0] = 1;
  } while (--n);
  return 3;
}
int main(void) { return f(1); }
```
| | line 11 |
|---|---|
| expected (the `// expect-error`) | `read before anything is written` |
| tcc -O0, -O1, -O2, -Os -Wlifetime | nothing |

Control `out/p5.c` (same loop with `i++` before the declaration, so the declaration is not at the block start) and
`out/p4.c` (for loop) report the error correctly at every level.

## Root cause
Pass: none (the -Wlifetime IR check, `un_agg_check`).
source/ir/lifetime.c:8223: `if (cfg->blocks[t].start_idx > bb->start_idx) ua_declare(...)`; `ua_block` (line 8105) applies
only the declarations after its block's first instruction. The control p5.c (declaration moved off the block start:
reported) supports this; the self edge as the cause is read from the code, not from a dump of the dataflow.
Missing condition: a backward (or self) edge to a block that starts at a declaration must also apply that declaration.

## Regression lock
none

## Likely fix
Apply `ua_declare(&c, cfg->blocks[t].start_idx, &eu, &es)` on every edge (drop the `>` test); `ua_block` skips the
declaration at its own block start (`i > bb->start_idx`) so the edge is the only place it is applied.

The scalar check's twin (`un_declare` on edges, lifetime.c:7943-7944) has the same forward-edge test; whether it
misses `int x = undefined;` at the start of a do-while body was not tried.

**Fix complexity:** M (see the second way: a `switch` needs more than the back-edge fix)

## Second way

**Found:** 2026-12-13 (Sonnet review of `un_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (programs), claude-opus-5-5 (verification, `out/s3.c`, `out/s4.c`)

No loop is needed, and the scalar check has the same test. The `switch` dispatch is emitted after the case bodies, so
every edge from it goes to a block that starts earlier. A declaration that is the first thing in a `case` (or after a
label reached only by a backward `goto`) is applied on no edge at all: the variable is never uninitialised, and a read
of it is silent even on the first entry. This holds for aggregates (`un_agg_check`, source/ir/lifetime.c:8223) and, by
the twin test at line 7944, for scalars (`un_check`), so -Wuninitialized in plain C misses it too.

`out/s1.c` (judge `o0`; gcc -O1 warns at line 10 with -Wmaybe-uninitialized):
```c
// diag: -Wuninitialized -Wmaybe-uninitialized
volatile int g;
__attribute__((noinline)) int f(int k)
{
  switch (k)
  {
  case 1:
  {
    int x;
    g = x; // expect-warning: 'x' is used uninitialized
    return 1;
  }
  default:
    return 2;
  }
}
int main(void) { return f(0); }
```
`out/s3.c`, function `f`, the aggregate form (judge `o0`):
```c
// diag: -Wlifetime
#pragma yasc
volatile int g;
int f(int k);
int f(int k)
{
  switch (k)
  {
  case 1:
  {
    char b[4] = undefined;
    g = b[0]; // expect-error: read before anything is written
    return 1;
  }
  default:
    return 2;
  }
}
int main(void) { return f(0); }
```
| | s1.c line 10 | s3.c, the read in `f` |
|---|---|---|
| expected | `'x' is used uninitialized` | `'b' is read before anything is written to it` |
| tcc -O0, -O1, -O2, -Os | **nothing** | **nothing** |
| control: `g = 0;` before the declaration (`ctl` in out/d2.c and out/s3.c) | reported | reported |

Also silent (judge `o0`): `int x = undefined;` in a case under `#pragma yasc` (`out/s2.c`), `switch (k) { int x; case 1:
g = x; ... }` (`f` in `out/d2.c`), a label reached by a backward `goto` (`h` in `out/t1.c`). The loop form of the report
above does exist for scalars: `do { int b; g = b; b = 1; } while (--n);` (`out/d3.c`, `out/d1.c`) is taken as "may be
used" instead of "is used", so with `-Wuninitialized` alone nothing is printed; gcc says "is used uninitialized".

The likely fix above (drop the `>` test) is not enough of a rule: in `char b[4] = undefined; do { if (n == 3) b[0] = 1;
else g = b[0]; } while (--n);` (`out/s4.c`, no diagnostic today, correct) the declaration has the same event index as
the loop header, and applying it on the back edge would forget the write (read from the source, not tried). The event
must tell "declared before the label" from "declared after it": record it in the front end, or give the declaration a
marker instruction of its own, and use it in both checks.

Missing condition: a declaration at a block's first instruction must be applied on every edge that enters the declared
scope from outside it, whatever the order of the two blocks. **Fix complexity:** M
