# An inline asm memory operand naming a global symbol links as a PC12 load of that symbol and fails past ±4 KB

**Status:** open · **Severity:** correctness (the compile fails: the link errors out) · **Found:** 2026-12-14 (while extending the test of `asm-memory-operand-loses-its-address.md`) · **Reported by:** qwen3.8-flash-next-iq3_xxs

## Summary

`"m"(gs)` / `"m"(g_struct.b)` with a file-scope object: the operand is emitted as a pc-relative literal load whose
relocation names the **symbol**, so the load only reaches if the object lies within ±4095 bytes of the instruction.
Linked with newlib for the MPS2-AN505 test image it does not, and the link stops with
`tcc: error: literal relocation out of range: 10000160,54`. Every -O level, -O0 included; `-c` alone succeeds, so it
is the link that fails. A frame-slot operand of the same shape is fine (tests/ir_tests/621_asm_memory_operand_frame.c).

## Reproducer

```c
#include <stdio.h>
int gs = 7;
struct { int a, b; } g_struct = { 1, 2 };
__attribute__((noinline)) int g(void)
{
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(gs));
  return r;
}
__attribute__((noinline)) int h(void)
{
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(g_struct.b));
  return r;
}
int main(void)
{
  printf("%d %d\n", g(), h());   // expect: 7 2
  return 0;
}
```

`cd tests/ir_tests && ../../.venv/bin/python run.py -c FILE.c --cflags=-O1` (any level, -O0 included):

```
tcc: error: literal relocation out of range: 10000160,54
make: *** [Makefile:268: build/FILE.elf] Error 1
```

`h()` (`"m"(g_struct.b)`) fails the same way. Reference (arm-none-eabi-gcc -O2 on QEMU): `7 2`. The object file alone
(`armv8m-tcc -O1 -c`) builds, and its whole access is one instruction:

```
0:  f8df 0000   ldr.w r0, [pc]      @ 4 <g+0x4>
        0: R_ARM_THM_PC12  gs
```

## Root cause

The operand is lowered as `ldr.w rt, [pc, #x]` with `x` to be resolved against the symbol:
`source/backend/arch/arm/arm-link.c:relocate`, `case R_ARM_THM_PC12` (line 344) computes
`x = val + addend - addr - 4` from the symbol's address and errors at line 360 when `x` leaves `[-0xfff, 0xfff]`.
That is the right encoding for a *pool entry next to the code*, which is how a frame-slot or a literal operand gets
an "m"; for a symbol it asks the pc to reach the object itself, and `.data` after a newlib link is far outside the
range. Nothing puts the symbol's *address* in a pool and loads through it.

Missing condition: **the pc-relative form is only used when the object is known to sit in the pool next to the
code**; a symbol operand needs the address materialised (pool entry + `ldr rt, [rx]`, or `movw`/`movt` + `ldr`).

## Regression lock

None. tests/ir_tests/621_asm_memory_operand_frame.c locks the frame-slot forms only.

## Likely fix

In the lowering of a memory-constraint operand whose SValue names a symbol: emit the symbol's address into the
function's literal pool and load through the register, as the far-slot forms already do (see the note at the top of
tests/ir_tests/621_asm_memory_operand_frame.c on slots past 255 bytes).

**Fix complexity:** S
