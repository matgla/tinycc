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

**Fix complexity:** S
