# `__builtin_apply_args` in a function with a frame over 4 KiB: ICE "received invalid opcode: 0x0" in the prologue

**Status:** open · **Severity:** compiler crash (rejects valid program) · **Found:** 2026-12-14 (Sonnet review of `tcc_gen_machine_prolog`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The prologue materialises the incoming-stack-arguments pointer of the apply-args block with one `add ip, fp|sp, #imm`.
When the frame makes that offset larger than 4095, `th_add_imm` has no encoding and `ot_check` raises an internal error.

## Reproducer

`out/aa_big.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int sum(int a, int b, int c, int d)
{ return a + b * 10 + c * 100 + d * 1000; }
__attribute__((noinline)) int fwd(int a, int b, int c, int d)
{
#ifdef __clang__
  return sum(a, b, c, d);
#else
  volatile char buf[4101];
  buf[0] = 1;
  buf[4100] = 2;
  __builtin_return(__builtin_apply((void (*)())sum, __builtin_apply_args(), 16));
#endif
}
int main(void) { printf("%d\n", fwd(1, 2, 3, 4)); return 0; }
```

| build | output |
|---|---|
| hosts (clang: direct call; gcc: real `__builtin_apply`) | `4321` |
| tcc -O0 / -O1 | `aa_big.c:18: error: compiler_error: received invalid opcode: 0x0` |

Judge: `error`. With `buf[4040]` it compiles; with `buf[4072]` it fails (both -O0 and -O1). gdb: `ot_check` <-
`tcc_gen_machine_prolog` <- `tcc_ir_codegen_generate`.

## Root cause

Pass: none (codegen). `tcc_gen_machine_prolog`, `source/backend/arch/arm/thumb/arm-thumb-frame.c:587`:
`ot_check(th_add_imm(R_IP, fp_or_sp, offset_to_args, ...))`. `offset_to_args` spans the whole frame, and it is the only
immediate-carrying `ot_check` in the prologue (the others are push/mov/vmov).

Missing condition: an `offset_to_args` above 4095 must be built in a register (movw/movt or literal, then add) instead
of a single `add` immediate.

## Regression lock

None.

## Likely fix

Use the large-offset path the prologue already has for stack-parameter loads (`prologue_load_stack_param`, lines
~170-192): load the constant into IP, then `add ip, ip, fp|sp`.

**Fix complexity:** S
