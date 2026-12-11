# -Wreturn-local-addr: `int *p = k ? &x : &y; return p;` (a `?:` temp set in two blocks) is not reported

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `lt_dangling_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `?:` leaves its value in a temp that is set in two basic blocks and read in a third. In the -Wreturn-local-addr
dataflow of `lt_dangling_check`, `dp_value` returns a TEMP's state only while `tgen[pos] == c->gen`, i.e. inside the
block that set it; in the join block it reads 0, so the variable assigned from the temp holds no frame address and
`return p` is silent at every level. The `if (k) p = &x; else p = &y;` form is reported. gcc -O2 reports both.

## Reproducer
```c
// diag: -Wreturn-local-addr -Wdangling-pointer
#include <stdio.h>
__attribute__((noinline)) int *f6(int k) {
  int x = k, y = 2;
  int *p = k ? &x : &y;
  return p; // expect-warning: may return the address
}
int main(void) { printf("%d\n", f6(1) != 0); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -Wreturn-local-addr -c`:

| program (pack `out/`) | line | gcc -m32 -O2 | tcc -O0, -O1, -O2, -Os |
|---|---|---|---|
| a4.c f6 `int *p = k ? &x : &y; return p;` | 6 | `function returns address of local variable` | nothing |
| e1.c w2 `p = &x; q = &y; p = k ? p : q; return p;` | 15 | warning | nothing |
| control a4.c f7 `for (...) p = &x; return p;` | 12 | warning | `may return the address of a local variable (held in 'p')` |

Judge verdict `o0` for a4.c and e1.c (e1.c's w1 and w3 are reported by tcc as expected).

## Root cause
Pass: none (diagnostic, -Wreturn-local-addr).
Raw IR of f6 at -O0:
```
0002: TEST_ZERO P0
0003: JMP to 6  if "=="
0004: T1 <-- &V0
0005: JMP to 8
0006: T2 <-- &V1
0007: JMP to 9
0008: T2 <-- T1 [ASSIGN]
0009: V2 <-- T2 [ASSIGN]
0010: T3 <-- V2 [LOAD]
0011: RETURNVALUE T3
```
- source/ir/lifetime.c:8538 (`dp_block`): `c->gen++` for every block; 8629-8636 record a temp's state with the
  current `gen`.
- source/ir/lifetime.c:8455-8459 (`dp_value`, TEMP case): `c->tgen[pos] == c->gen` fails for T2 read in block 9
  (set in blocks 6 and 8), so `V2 <-- T2` gives V2 state 0. The pre-pass (8744-8753) sets `tflag` linearly (last definition in program order), so V2 is in
  `c.vars`, but the dataflow never gives it a frame address.
The cause is read from the code and the IR, not confirmed by a patch.
Missing condition: a temp holding a frame address in a predecessor of a join must keep that state in the successor.
Same missing condition as dangling-block-address-through-ternary-temp-not-followed.md, but in the -Wreturn-local-addr
dataflow (`dp_value` / `dp_block`), not in `bs_block` / `bs_vreg`: a fix to one does not fix the other.

## Regression lock
none

## Likely fix
Carry the state of temps defined in more than one block in the block-out state (as `in` does for variables), or OR
the DP flags of every definition of such a temp.

**Fix complexity:** M
