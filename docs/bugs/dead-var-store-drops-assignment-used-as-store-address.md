# dead_var_store deletes `pp = &p` when the assignment's result is the address of a store, `*(pp = &p) = b`

**Status:** open · **Severity:** correctness (miscompile, wrong code at -O1 up) · **Found:** 2026-12-08 (Sonnet review of `objsize_addr_taken`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, reduction, cause)

## Summary
`*(pp = &p) = b` lowers to `V1 <-- &V0` followed by a STORE whose address operand is the variable itself,
`V1***DEREF*** <-- T0`. `tcc_ir_opt_dead_var_store_elim` counts a VAR as read only when it is a src1/src2/MLA
accumulator operand or the dest of STORE_INDEXED/STORE_POSTINC; the dest of a plain STORE through the variable is not
counted. With `pp` never read otherwise, the pass decides V1 is dead and NOPs `V1 <-- &V0` while the STORE through V1
stays, so the store goes through an undefined register and `p` keeps its old value.

Sonnet found it with `&p` inside a VLA bound in `sizeof` (out/t5.c) and suspected a lost address-taken mark; the
statement form below has no sizeof and no VLA and fails the same way.

## Reproducer
`out/t6.c`:
```c
#include <stdio.h>
__attribute__((noinline)) static int f(int n, int *a, int *b)
{
  int *p = a;
  int **pp = 0;
  *(pp = &p) = b;
  printf("%d\n", n * 4);
  return *p;
}
int main(void)
{
  int x = 1, y = 2;
  printf("%d\n", f(3, &x, &y));
  return 0;
}
```

| | output |
|---|---|
| hosts (gcc, clang), tcc -O0 | `12 2` |
| tcc -O1, -O2, -Os | `12 1` |
| tcc -O1, -O2, -Os with TCC_DISABLE_PASS=dead_var_store | `12 2` |

Judge verdict `hit` (irexec names dead_var_store) for t6 and for Sonnet's t5 (`sizeof(int[(*(pp = &p) = b, n)])`,
same output); t5 is also fixed by disabling the pass at -O1/-O2. out/t1.c (the same shape with malloc) gets an irexec
verdict naming dead_var_store. `int **pp = &p;` followed by `sizeof(int[(*pp = b, n)])`, and `sizeof(int[(*&p = b, n)])`, are right at -O1;
`int arr[(*(pp = &p) = b, n)];` (a VLA declaration, no sizeof) is wrong at -O1 like t6.

## Root cause
Pass: dead_var_store.
source/opt/flat/memory/var_store_elim.c, `tcc_ir_opt_dead_var_store_elim`: the read scan (lines 160-186) marks the
dest of STORE_INDEXED/STORE_POSTINC as a pointer read (line 181) but not the dest of a TCCIR_OP_STORE whose dest is
the VAR used as an address (lval). IR at -O1 before the pass: `V1 <-- &V0`, `V1***DEREF*** <-- T0 [STORE]`; after
it: the LEA is gone and the STORE still reads V1 (`-dump-ir-passes=all`).

Missing condition: a STORE whose destination is an lvalue through a VAR reads that VAR.

## Regression lock
none

## Likely fix
In the read scan, treat the dest of TCCIR_OP_STORE (and any op whose dest is an lval through a vreg) as a read of
that VAR, as is done for STORE_INDEXED/STORE_POSTINC.

**Fix complexity:** S
