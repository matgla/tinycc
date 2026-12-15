# `__builtin_apply_args` / `__builtin_apply` under hard float: VFP argument registers are not saved or replayed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-15 (Sonnet review of `tcc_gen_machine_prolog`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

On ARM the apply-args block is `[stack_args_ptr, r0, r1, r2, r3]` only. With `-mfloat-abi=hard`, float/double
arguments arrive in s0-s15/d0-d7, which the prologue does not save and `__builtin_apply` does not reload, so the
forwarded call sees whatever the body left in the VFP registers. (The x86_64 backend saves xmm0-7 in its block.)

## Reproducer

`out/bb_hfapply.c` (`// float-abi: hard`):

```c
#include <stdio.h>
__attribute__((noinline)) int callee(float a, float b) { return (int)(a * 100 + b); }
volatile float vf = 7;
volatile float vs;
__attribute__((noinline)) int fwd(float a, float b)
{
#ifdef __clang__
  vs = (vf + 1) * (vf + 2);
  return callee(a, b);
#else
  void *args = __builtin_apply_args();
  float x = vf, y = vf;
  vs = (x + 1) * (y + 2);
  __builtin_return(__builtin_apply((void (*)())callee, args, 16));
#endif
}
int main(void) { printf("%d\n", fwd(3, 4)); return 0; }
```

| build | output |
|---|---|
| hosts (clang: direct call; gcc: `__builtin_apply`) | `304` |
| tcc -O0 / -O1 / -O2, hard float | `972` |
| tcc, soft float | `304` |

Judge: `o0`. `972` = `9*100 + 72`: the callee receives the body's temporaries (`vf + 2`, the product) in s0/s1.

## Root cause

Pass: none (codegen). `tcc_gen_machine_prolog`, `source/backend/arch/arm/thumb/arm-thumb-frame.c:577-595` stores only IP
and r0-r3; the block size is fixed at 20 bytes in `source/frontend/gen/builtin/fp.c:111-113`; `__builtin_apply`
(`source/backend/arch/arm/thumb/arm-thumb-call.c`, comment block at ~5617) restores only r0-r3.

Missing condition: under the VFP calling convention the block must also hold the VFP argument registers (s0-s15), saved
in the prologue and reloaded before the forwarded call.

## Regression lock

None.

## Likely fix

When the hard-float ABI is in use, grow the block by 64 bytes, `vstm` s0-s15 into it in the prologue and `vldm` them in
`__builtin_apply` before the BLX (as the x86_64 backend does for xmm0-7).

**Fix complexity:** M
