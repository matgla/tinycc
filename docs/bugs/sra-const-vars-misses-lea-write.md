# sra: `p = &x` is not counted as a write of p, so `if (c) p = 0` makes p always null

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/torture/pr124868.c`. Wrong code, -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
int a;
__attribute__((noinline)) void c(int b) { printf("%d\n", b); }
__attribute__((noinline)) int d(void)
{
  int g = 5, *h = &g;
  if (a)
  {
    int **i = &h;
    *i = 0;
  }
  c(*h);
  return h != 0;
}
int main(void) { printf("%d\n", d()); return 0; }
```

Expected `5` and `1` (tcc -O0); -O1, -O2 and -Os print what lies at address 0, then `0`. `TCC_DISABLE_PASS=sra` mends the
gcc.dg file, and so does disabling `const_var_prop`, which brings the IR into this shape.

## What happens

```
0001: V1 <-- &V0            [LEA]
0003: JMP to 7  if "=="
0006: V1 <-- #0 [STORE]
0007: T1 <-- V1 [ASSIGN]
```

`sra_forward_const_vars` (`source/opt/flat/memory/sra.c`) collects the VARs that only ever receive one constant. Its first
loop handles a LEA by ruling out the **source** VAR, whose address is taken, and then `continue`s. The LEA's destination
V1 is written there too, with a value that is no constant, but nothing records that. The only write seen is `#0`, so every
read of V1 becomes `#0`.

## The condition that is missing

Every instruction with a VAR destination is a write of that VAR, LEA included.

## Direction of a fix

For `TCCIR_OP_LEA`, do not `continue` after marking the source: fall through to the destination part, where `ok_op` is
false for a LEA and sets `st[k] = 2`. Look at ASM_INPUT/ASM_OUTPUT too: they share the early `continue`.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: sra_forward_const_vars (opt/flat/memory/sra.c): let the LEA case fall through to the destination part instead of continue, so st[k] = 2 for a LEA destination; check the ASM cases.)
