# Replacing a call to a constant-returning function drops a volatile read in its arguments (-O2)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_const_call_replace`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
At -O2 (`opt_ipc`) a call to a function known to return a constant is replaced by that constant, and every
`FUNCPARAM` of the call is turned into a NOP. When an argument is a volatile object, the IR names it directly in the
`FUNCPARAM` (`PARAM0 GlobalSym***DEREF***`), so the NOP deletes the volatile read itself. C 5.1.2.3p6: volatile
accesses are observable behaviour; the argument is evaluated even if the callee ignores it. The output-comparing
judge cannot see it (no output depends on the read); the disassembly can.

## Reproducer
```c
extern volatile int reg;
__attribute__((noinline)) static int one(int a) { return 1; }
int arg(void) { return one(reg); }
```
`arg` at -O0 and -O1 (the read of `reg` is `ldr r0, [r0, #0]`):
```
   6:	f8d9 0000 	ldr.w	r0, [r9]        R_ARM_THM_BF18 reg
   a:	6800      	ldr	r0, [r0, #0]
   c:	f7ff fffe 	bl	0 <one>
```
at -O2 and -Os (no read):
```
   4:	2001      	movs	r0, #1
   6:	4770      	bx	lr
```
gcc -O2 keeps the load. IR at -O2: before optimizations `PARAM0[call_0] GlobalSym(1235)***DEREF***`,
`CALL GlobalSym(1236) --> T0`, `RETURNVALUE T0`; after loop rotation `T0 <-- #1 [ASSIGN]`, `RETURNVALUE T0`.
Original program: `const_call_fold__tcc_ir_opt_const_call_replace/out/vol2.c`.

## Root cause
Pass: `const_call_replace` (source/opt/function_pipeline.c:48-52, gated by `opt_ipc`, set at -O2 in
source/driver/libtcc.c:5344; no `TCC_DISABLE_PASS` name).
- source/opt/flat/scalar/const_call_fold.c:195-203 (`tcc_ir_opt_const_call_replace`): every `FUNCPARAMVAL` /
  `FUNCPARAMVOID` with the call's id becomes `TCCIR_OP_NOP`, whatever its operand.
Missing case: a parameter whose operand is a memory access that must stay (volatile, `tcc_ir_access_is_volatile`).

## Regression lock
none

## Likely fix
For a parameter whose source is a volatile lvalue, turn the `FUNCPARAMVAL` into a load into a fresh temp (an
`ASSIGN`/`LOAD` the DCE keeps because it is volatile) instead of a NOP; NOP the others as now. Or skip the
replacement for a call with such an argument.

**Fix complexity:** S
