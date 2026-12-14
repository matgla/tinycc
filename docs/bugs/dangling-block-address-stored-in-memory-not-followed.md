# -Wdangling-pointer: a block-local address stored in memory (struct member, array element, global, through `&q`) is not followed

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `bs_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`bs_block` (source/ir/lifetime.c) follows a block-local array's address only through variables and temps. Written to
memory -- `s.p = buf`, `a[0] = buf`, a global `g = buf`, or read back through `char **pp = &q` -- it is lost, and the
use after the block (`use(s.p)`, `use(a[0])`, `use(g)`, `use(*pp)`) gets no "scope has ended" warning at any level.
gcc -O2 -Wdangling-pointer=2 reports every one of them ("using a dangling pointer to 'buf'").

## Reproducer
```c
// diag: -Wdangling-pointer
#include <stdio.h>
struct S { char *p; };
__attribute__((noinline)) int use(char *p){ return p[0]; }
__attribute__((noinline)) int f1(int c){
  struct S s;
  { char buf[8]; buf[0]=1; s.p = buf; }
  return use(s.p); // expect-warning: scope has ended
}
int main(void){ printf("%d\n", 0); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -c` (judge verdict `o0`):

| program (pack `out/`) | line | gcc -O2 -Wdangling-pointer=2 | tcc -O0, -O1, -O2, -Os |
|---|---|---|---|
| b2.c `s.p = buf; use(s.p)` | 9 | warning | nothing |
| b3.c `q = buf; char **pp = &q; use(*pp)` | 9 | warning | nothing |
| b3.c `a[0] = buf; use(a[0])` | 15 | warning | nothing |
| a2.c `g = buf; use(g)` (g global) | 15 | warning | nothing (only line 14: "stored in global 'g'", another check) |
| a4.c `char **pp = &q; use(*pp)` | 20 | warning | nothing |

Control: `q = buf; use(q)` with `q` a local variable warns ("'q' points into 'buf', whose scope has ended", a1.c).

## Root cause
Pass: none (diagnostic, -Wdangling-pointer).
- source/ir/lifetime.c:8975-8976 (`bs_block`): an instruction whose destination is not a vreg (a STORE to memory)
  `continue`s; the stored pointer is only checked as a use of an already dead value, never recorded.
- source/ir/lifetime.c:8979-8981: a LOAD through a pointer (`src1` an lvalue vreg) gives the destination no state, so
  a read back from memory is 0 (neither live nor dead).
- source/ir/lifetime.c:9117-9161 (the pre-scan in the caller): only vreg destinations become followed variables.
Missing condition: a pointer to the block's object written to memory that outlives the block must stay followed (or
its loss must be said).

## Regression lock
none

## Likely fix
Follow memory cells with a constant frame address (another local's slot, `s.p`, `a[0]`, `q` whose address is taken)
as followed variables for STORE and LOAD; treat a store of a live pointer to a global or through an unknown pointer as
an escape that makes any later load of that location suspect.

**Fix complexity:** M
