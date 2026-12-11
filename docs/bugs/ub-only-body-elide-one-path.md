# ub_only_body_elide empties a function whose stores are undefined on one path only

Found by the interpreter's check after register allocation (`docs/ir_checks.md`) on
`gcc.dg/vect/vect-early-break_96-pr113136.c`. Wrong code, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
/* the store's address is undefined only when c is 0 */
__attribute__((noinline)) void f(int c, int *a)
{
  int i, *p;
  if (c)
    p = a;
  else
    p = a + i;
  *p = 1;
}
int main(void) { int x = 0; f(1, &x); printf("%d\n", x); return 0; }
```

Expected `1` (gcc, tcc -O0 and -O1); tcc -O2 and -Os print `0`: `f` is a lone `bx lr`.

## What happens

`tcc_ir_opt_ub_only_body_elide` (`source/opt/flat/dce/ub_only_body_elide.c`) marks a TEMP tainted when **any** of its
definitions reads something uninitialised, and takes a store through a tainted TEMP for undefined behaviour. After phi
resolution the TEMP has one definition per incoming edge, so "some path makes it undefined" is read as "every path does".
In the gcc.dg file the pointer comes round a loop whose first iteration is fine.

## The condition that is missing

The body may go only when every path from the entry to a return executes something undefined. Being tainted has to be a
greatest fixpoint over the definitions (all of them tainted), not a least one over any.
Even then a path that reaches no store at all is fine: it stores nothing and returns.

## Direction of a fix

Taint a TEMP only when all its definitions are tainted: start with every TEMP that has a definition tainted, and take out
those with an untainted definition until nothing changes. A definition with two sources is tainted by either one. Check
`tcc_ir_opt_uninit_local_ub` and `tcc_ir_opt_const_return_uninit_elide` for the same shape.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_ub_only_body_elide in opt/flat/dce/ub_only_body_elide.c must change its taint from "any definition tainted" to a greatest fixpoint over all definitions (multi-def TEMPs after phi resolution), and tcc_ir_opt_uninit_local_ub / const_return_uninit_elide need checking for the same shape.)
