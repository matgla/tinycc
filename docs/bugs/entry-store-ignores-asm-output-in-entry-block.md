# entry_store forwards a constant over an inline asm output written through the address of the member

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `sra_forward_const_vars`) · **Reported by:** claude-sonnet-5-5 (program), claude-opus-5-5 (cause)

## Summary
A register output of `asm` that goes to a struct member. The read after the asm takes the initialiser. Wrong code at -O1, -O2 and -Os.

## Reproducer
```c
#include <stdio.h>
struct P { int x, y; };
__attribute__((noinline)) int e2(int c){ struct P p = {5,0}; __asm__ volatile("" : "=r"(p.y) : "0"(c)); return p.x + p.y; }
int main(void){ printf("%d\n", e2(3)); return 0; }
```

clang, gcc and tcc -O0: `8`. tcc -O1, -O2, -Os: `5`. Right with `TCC_DISABLE_PASS=entry_store`.

## Root cause
```
0003: T0 <-- Addr[StackLoc[-12]]
0004: T1 <-- T0 ADD #4
0009: T1***DEREF*** <--            the asm and its output operand
0010: T7 <-- StackLoc[-8] [LOAD]   becomes T7 <-- #0
```
`source/opt/flat/memory/entry_store_prop.c`. The scan after the entry block (from 654) drops every entry at an instruction with `IR_HZ_ASM`.
Here the asm is inside the entry block. The scan of the entry block was not read line by line.

Missing condition: **no asm lies between the store and the read, in the entry block too**.

## Regression lock
None.

## Likely fix
Not tried. Drop the entries at an asm in the entry block's own scan, as the later scan does.

**Fix complexity:** S
