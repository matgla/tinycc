# -Wdangling-pointer: a block-local address that passes through `?:` (a temp set in two basic blocks) is not followed

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `bs_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`q = c ? buf : 0;` inside the block, or `r = c ? q : q + 1;` / `r = c ? q : 0;` with `q` already dead, then a use of
the result after the block: no "scope has ended" warning at any level. The same assignment written as
`if (c) q = buf;` warns. gcc -O2 -Wdangling-pointer=2 reports all of them ("dangling pointer 'q' to 'buf' may be used").

## Reproducer
```c
// diag: -Wdangling-pointer
#include <stdio.h>
__attribute__((noinline)) int use(char *p){ return p[0]; }
__attribute__((noinline)) int f1(int c){
  char *q = 0;
  { char buf[8]; buf[0]=1; q = c ? buf : 0; }
  return use(q); // expect-warning: scope has ended
}
__attribute__((noinline)) int f2(int c){
  char *q = 0;
  { char buf[8]; buf[0]=1; if (c) q = buf; }
  return use(q); // expect-warning: scope has ended
}
int main(void){ printf("%d\n", 0); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -c` (judge verdict `o0`):

| program (pack `out/`) | line | gcc -O2 -Wdangling-pointer=2 | tcc -O0, -O1, -O2, -Os |
|---|---|---|---|
| b4.c f1 `q = c ? buf : 0` | 8 | warning | nothing |
| b4.c f2 `if (c) q = buf` (control) | 13 | warning | warning |
| b1.c `r = c ? q : q + 1` (q dead) | 9 | warning | nothing |
| a3.c f3 `r = c ? q : 0` (q dead) | 22 | warning | nothing |

## Root cause
Pass: none (diagnostic, -Wdangling-pointer).
The raw IR of f1:
```
0002: TEST_ZERO P0
0003: JMP to 5  if "=="
0004: JMP to 7
0005: T0 <-- #0 [LOAD]
0006: JMP to 8
0007: T0 <-- Addr[StackLoc[-8]]
0008: V0 <-- T0 [ASSIGN]
```
source/ir/lifetime.c:8949 (`bs_block`): `c->gen++` for every block, and `bs_vreg` (8882) trusts a temp's state only
while `tgen[pos] == c->gen`, i.e. within the block that set it. T0 is set in blocks 5 and 7 and read in block 8, so
the ASSIGN to V0 reads state 0 and q is neither live nor dead after the block.
Missing condition: a temp set in one basic block and read in another must carry its BS_* state (the merge over its
definitions).

## Regression lock
none

## Likely fix
Keep temp state in the block dataflow (per-block in/out for multi-block temps, as `in_l`/`in_d` do for variables),
or OR the BS_* flags of every definition of a temp that is defined in more than one block.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `dp_block`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`int *p = c ? &x : &y; return p;` returns a local's address on both paths; gcc -O2 -Wreturn-local-addr reports it,
tcc says nothing at any level. The same assignment written `if (c) p = &x; else p = &y;` is reported "'f' may
return the address of a local variable (held in 'p')".

## Reproducer
`out/a8.c`:
```c
// diag: -Wdangling-pointer -Wreturn-local-addr
#include <stdio.h>
int *g; int *garr[4]; int gi;
__attribute__((noinline)) int *f(int c, int *h) {
  int x = 1, y = 2;
  int *p = c ? &x : &y;
  return p; // expect-warning: may return
}
int main(void){ int z=0; printf("%d\n", f(1,&z)!=0); return 0; }
```

| | line 7 |
|---|---|
| expected (gcc -O2: `function returns address of local variable`) | warning |
| tcc -O0, -O1, -O2, -Os | no output |
| tcc, `if (c) p = &x; else p = &y;` | warning |

Judge verdict `o0`.

## Root cause
Pass: none (diagnostic, -Wreturn-local-addr).
- source/ir/lifetime.c:8458 (`dp_value`) with 8629-8637 (`dp_block`): a TEMP's state is kept only for the block
  that defined it (`tgen[pos] == gen`, and `gen` is bumped at every block, 8538). `?:` makes one temp assigned
  in both arms (two blocks) and read in the join block, where it reads as 0, so `p` gets no frame state.
  (Shown by the if/else control; the per-block rule is read from the source.)
Missing condition: a temp defined in more than one block (a ?: result) must carry the join of its definitions to
the block that reads it.

## Regression lock
none

## Likely fix
Treat temps defined in several blocks like followed variables (a bit in the dataflow state, joined at block entry),
or pre-scan them and give the reader the union of the arms' values. The same per-block design in `bs_block`
(block-scope check) is reported separately (the bs_block report "a block-local address that passes through ?:").

**Fix complexity:** M
