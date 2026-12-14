# known_bits keeps a stack slot's constant over calls when the slot's address reached them through an inline asm output

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `sccp_apply`, escape channels) · **Reported by:** claude-sonnet-5-5

## Summary
The address of a local array goes through `asm("" : "=r"(t) : "0"(x))` before the array is written. `t` is handed to a function that
keeps it, and a later call writes through it. The compare after the calls reads the first stored constant. Wrong code at -O1, -O2 and -Os.

## Reproducer
Program: `~/.cache/tinycc-review/batch3/sccp_apply/out/kb_asm_escape.c`
```c
#include <stdio.h>
void *gp;
__attribute__((noinline)) void reg(void *p){ gp = p; }
__attribute__((noinline)) void poke(int v){ *(int*)gp = v; }
__attribute__((noinline)) int f(int a){ int x[4]; void *t; __asm__ volatile("" : "=r"(t) : "0"(x)); x[0] = 5; x[1] = a; reg(t); poke(a); if (x[0] == 5) return a + 1; return a - 1; }
int main(void){ printf("%d\n", f(9)); return 0; }
```
clang, gcc, tcc -O0: `8`. tcc -O1, -O2, -Os: `10`. Right with `TCC_DISABLE_PASS=known_bits`. (With the asm after the stores it is right: the asm drops the slots.)

## Root cause
`CMP StackLoc[-20],#5` becomes `CMP #5,#5` in `known_bits`, after
```
0000: VReg? <-- Addr[StackLoc[-20]]
0002: V0 <--                      the asm and its output
0003: StackLoc[-20] <-- #5 [STORE]
0009: CALL poke
```
`source/opt/flat/scalar/known_bits.c`: `kb_call` (1612) invalidates the slots only when `stack_addr_escaped` is set. That flag is set by
a store of a stack address (`kb_store`, 1525) and by `kb_call_exposes_stack_addr`; an asm input holding `Addr[StackLoc]` sets nothing, and
the asm output V0 is not tracked as an address. The asm handler only drops the slots known at that moment, and the store comes after it.

Missing condition: **an asm that takes a stack address as input (or any asm) sets `stack_addr_escaped`**.

## Regression lock
None.

## Likely fix
Set `st->stack_addr_escaped = 1` in the asm handler of `known_bits` when it drops the slots, and for an asm that has a stack address input.
`ssa:sccp` handles the same program (its escape walk floods an asm output into the VAR and sets esc_all).

**Fix complexity:** S
