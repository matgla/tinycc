# ssa:load_cse forwards a narrow constant without the load's extension

**Status:** closed (fixed 2026-12-24: `narrow_store_imm_forwardable` now checks `irop_get_tag(imm) == IROP_TAG_IMM32` instead of `irop_is_immediate(imm)` so pooled `IROP_TAG_I64` immediates are not mistaken for their `pool_idx` on 32-bit targets)

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/20020517-1.c`. Wrong code, -O1 up.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(void)
{
  int i;
  char *p = (char *)&i;
  *p = -10;
  return *(unsigned char *)p;
}
int main(void) { printf("%d\n", f()); return 0; }
```

Expected `246`; prints **`-10`**.

## What happens

```
T3***DEREF*** <-- #-10 [STORE]        a byte
T2 <-- T3***DEREF*** [LOAD]           a byte, zero extended: replaced by #-10
```

## The condition that is missing

A stored constant may replace a load of 8 or 16 bits only after truncating it to the width and extending it as **the load** does. `narrow_store_imm_forwardable()` in `source/opt/ssa/memory/load_cse.c` states the condition (0..0x7f, 0..0x7fff) for the stack-slot table; here the address is `&V0` of an address-taken variable, another table or another path. Find every place that forwards an immediate and use the one test.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The immediate-forwarding site in load_cse.c for address-taken variables must call the same width-and-sign test as narrow_store_imm_forwardable.)
