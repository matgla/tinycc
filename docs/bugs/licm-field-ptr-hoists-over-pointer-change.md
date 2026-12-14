# ssa:licm_field_ptr hoists a load whose pointer the loop changes

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/tree-ssa/phiprop-3.c, -4, -5, -7`. Wrong code, -O1 up.

## Reproducer

```c
#include <stdio.h>
unsigned char c = 5, d = 7;
int j = 2;
__attribute__((noinline)) unsigned long f(void)
{
  unsigned char *y = &c;
  int i;
  unsigned w = 0;
  for (i = 0; i < j; i++) {
    w = *y;
    y = &d;
  }
  return w;
}
int main(void) { printf("%lu\n", f()); return 0; }
```

Expected `7`; prints **`5`**.

## What happens

```
0006: T4 <-- V0 LOAD_INDEXED #0       new, in the preheader
0009: T1 <-- V0 [ASSIGN]
0010: V2 <-- T4 [LOAD]                was T1***DEREF***
0011: V0 <-- GlobalSym(d) [ASSIGN]    V0 changes in the loop
```

## The condition that is missing

Loop invariance of `*p` needs p invariant, followed through copies to the variable itself: V0 has a definition inside the loop. The definition is an address constant, perhaps what the test for definitions overlooks.

## Variant: the pointer is redefined with ADD (2026-12-03)

### ssa:licm_field_ptr hoists a load whose pointer is redefined later in the loop (ADD/SUB chain)

**Status:** open · **Severity:** correctness (miscompile, -O1 up) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

Related to (same missing condition, other path): licm-field-ptr-hoists-over-pointer-change.md. That report
redefines the pointer by an address constant; here the pointer is redefined by `p = b + 2`, which the strip follows.

### Summary
fph_strip_ex resolves the load's address vreg through its single in-loop definition to a root with no definition in the loop.
It never checks that the definition comes before the use. A use that precedes the definition sees the entry value on the
first trip and the new value afterwards, so no single preheader load is right.

### Reproducer
Program: out/c1.c in this directory (function g). Core:

```c
struct S { int v; int w; struct S *next; };
__attribute__((noinline)) int g(struct S *p, struct S *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) { s += p->w; p = b + 2; }
  return s;
}
/* arr[8] = {{1,2,0},{3,4,0},{5,6,0},...}; g(&arr[0], &arr[0], 5) */
```

Output: tcc -O0, clang, gcc: `26`; tcc -O1, -O2, -Os: `30`. Also f (conditional `if (i == 1) p = b + 1;`: 16 vs 20)
and out/b1.c (local `q` instead of the parameter: 18/35 vs 20/41). Judge: "hit", irexec names ssa:licm_field_ptr.

### Root cause
source/opt/flat/loop/licm.c, fph_strip_ex (1328-1357): `n == 1` in-loop definition by ASSIGN or ADD/SUB-constant is followed
to its source (recursing to a root with n == 0), with no test that the def precedes every use on all paths
(or that the def dominates the use). The hoisted LOAD_INDEXED (2069-2103) uses that root. fph_note_write uses the same
strip for stores, with the same flaw (a store through the pre-definition pointer is placed on the new root).

Missing condition: a vreg followed through its in-loop definition must be defined before the use on every path, i.e. the def dominates the use in the loop body, or it has no use before it.

### Likely fix
In fph_strip_ex, when `n == 1`, accept the def only if def_idx < use index and the def's block dominates the use's block
(and, for the entry value, the vreg is not live into the header); otherwise return 0. Simplest: pass the use index and
require the def to dominate it in the CFG.

**Fix complexity:** M

## Second way: the pointer is a copy of a ternary's result, defined before the use (2026-12-06)

**Found:** 2026-12-06 (review of `ssa_gen_arm_indexed_chain`, a hit in another pass) · **Reported by:** Sonnet 5.5 (Claude Code), claude-opus-5-5

Here the definition comes before the use and dominates it, so the ADD variant's missing dominance test is not the cause.
The pointer variable is the copy of a value with two definitions, and the pass still takes the variable as a root.

```c
#include <stdio.h>
static int arr[300];
__attribute__((noinline)) int *getp(int i) { return arr + i; }
__attribute__((noinline)) int f(int j, int n, int c)
{
  int *p = getp(j);
  int *o = getp(j + 50);
  int s = 0;
  for (int k = 0; k < n; k++) {
    int *r = (k & c) ? p : o;
    s += r[3];
  }
  return s;
}
int main(void)
{
  for (int i = 0; i < 300; i++) arr[i] = i * 7 + 1;
  printf("%d\n", f(20, 6, 3));
  return 0;
}
```

Expected `1672` (tcc -O0, gcc, clang); tcc -O1, -O2, -Os print `1610616294`. Judge: "hit", irexec names
ssa:licm_field_ptr; `TCC_DISABLE_PASS=licm_field_ptr` gives the right output.

What happens (Sonnet's h3, function f3, which prints -1073729698 for 6002):

```
0021: V4 <-- T7 [ASSIGN]             T7: `T7 <-- V1 [LOAD]` on one arm, `T7 <-- V0 [LOAD]` on the other
0022: T8 <-- V4 ADD #12
0023: T9 <-- T8***DEREF*** SHL #1
after ssa:licm_field_ptr:
0012: T13 <-- V4 LOAD_INDEXED #12    new, in the preheader: V4 has no value there yet
0028: T9 <-- T13 SHL #1
```

`TCC_LICM_FPH_TRACE=1`: "hoisted field load (root=536870916 off=12)": the root is V4 itself. Under gdb,
`fph_loop_def(V4)` returns 0 although `V4 <-- T7 [ASSIGN]` is in the loop body. fph_strip_ex then takes V4 as a VAR whose
address is never taken and that has no in-loop definition, and stops there. Had the definition been counted, the strip
would have followed it to T7 (two definitions) and given up. The first reproducer above fails the same way: its
`V0 <-- GlobalSym(d) [ASSIGN]` is not counted either, so this is the report's own missing condition, here without an
address constant and with the definition before the use.

Missing condition: fph_loop_def must count every in-loop write of the vreg, including an ASSIGN to a variable's own slot
(the `tcc_ir_op_dest_is_lval` skip, or a body list that lacks the instruction, drops it), before fph_strip_ex calls the
vreg loop invariant.

### Likely fix
In fph_loop_def, count a definition whose dest names the vreg whether or not the dest is an lval of the variable's own
slot (only a store through the pointer is not a definition of it), and check it against glh_single_def_of. Then the
ADD variant's dominance test covers what is left.

**Fix complexity:** S

## Second way: a pointer chosen by a ternary inside the loop; the load is hoisted above its only definition (2026-12-10)

### ssa:licm_field_ptr hoists `*p` with `p = c ? x : y` assigned inside the loop, so the preheader reads p before it is set

**Status:** open · **Severity:** correctness (miscompile, -O1 up) · **Found:** 2026-12-10 (Sonnet review of `lf_occ_build`, lea_fold.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, reduction)

Same pass and the same overlooked in-loop definition of the pointer variable as the main report, reached another way:
there the pointer is redefined after the load; here its only in-loop definition comes before the load (from a
SELECT, which fph_strip_ex cannot strip), and the load is still hoisted to the preheader, where the variable has no
value yet.

### Summary
`for (...) { int *p = c ? x : y; s += *p; }`: the value of `p` is loop invariant, but it is computed inside the loop.
ssa:licm_field_ptr puts `T4 <-- V2 LOAD_INDEXED #0` in the preheader, before `V2 <-- T1` (the SELECT result), so the
load reads whatever was in p's register: here the other argument. Wrong at -O1, -O2, -Os; right at -O0 and with the
pass off.

### Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int *x, int *y, int c, int n){
  int s=0;
  for(int i=0;i<n;i++){
    int *p = c ? x : y;
    s += *p;
  }
  return s;
}
int main(void){ int a=4,b=9; printf("%d\n", f(&a,&b,0,3)); printf("%d\n", f(&a,&b,1,3)); return 0; }
```
| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `27 12` |
| tcc -O0 | `27 12` |
| tcc -O1 / -O2 / -Os (judge `hit`) | `27 27` |
| tcc -O1, `TCC_DISABLE_PASS=ssa:licm_field_ptr` (out/a.c: -O1/-O2/-Os, right too) | `27 12` |
| tcc -O1 / -O2, `-fno-lea-fold` (on out/a.c) | still wrong |

Files: out/b.c (this one), out/a.c (Sonnet's original: `int *p = c ? &a[1] : &b[2]` over two local arrays, `33 18 0`
expected, `117124 117124 0` at -O1/-O2/-Os, also right with the pass off).

IR of `f` at -O1, before and after the pass:
```
before ssa:licm_field_ptr          after
0002: CMP V1,P3                    0004: T4 <-- V2 LOAD_INDEXED #0    (new, preheader)
0005: T1 <-- P1 SELECT P0          0008: T1 <-- P1 SELECT P0
0010: V2 <-- T1 [ASSIGN]           0013: V2 <-- T1 [ASSIGN]
0011: T2 <-- V2 [ASSIGN]           0014: T2 <-- V2 [ASSIGN]
0012: V0 <-- V0 ADD T2***DEREF***  0015: V0 <-- V0 ADD T4
```

### Root cause
Pass: ssa:licm_field_ptr (shown by TCC_DISABLE_PASS; the judge's IR interpreter names it too). source/opt/flat/loop/licm.c,
Form B of the occurrence scan (around line 1955) accepts the deref when `fph_strip_ex` (line 1313) returns a root.
Reading the code, the strip of T2 should reach V2's in-loop def (line 0010), then T1, whose def is a SELECT, and fail
(line 1362 `return 0`); the hoisted load names V2 as the root, so V2's in-loop definition was not counted by
`fph_loop_def` (line 1272). Why it is missed was not traced (no debug build): an inference, the same gap the main
report shows (there `V0 <-- GlobalSym(d)` is also an in-loop def the strip should have refused).
Missing condition: a root with any definition inside the loop (wherever it sits) is not loop invariant.

### Regression lock
none

### Likely fix
Fix the main report's def test so that a VAR defined anywhere in the loop body is never a root; add out/b.c as a
second regression test.

**Fix complexity:** S
