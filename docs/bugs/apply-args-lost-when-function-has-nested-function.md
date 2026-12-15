# `__builtin_apply_args` in a function that contains a nested function: the prologue does not save r0-r3

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `tcc_gen_machine_prolog`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The parent's `func_save_apply_args` and `apply_args_offset` are global `tcc_state` fields. Compiling the nested functions
(between the parent's register allocation and its code generation) clears them, and they are not restored, so the
parent's prologue never fills the apply-args block and `__builtin_apply_args()` points at the wrong slot.
`__builtin_apply` then replays garbage.

## Reproducer

`out/aa_nested2.c` (also `out/aa_nested.c`):

```c
#include <stdio.h>
__attribute__((noinline)) int sum(int a, int b, int c, int d)
{ return a + b * 10 + c * 100 + d * 1000; }
__attribute__((noinline)) int fwd(int a, int b, int c, int d)
{
  void *args = __builtin_apply_args();
  __attribute__((noinline)) int twice(int v) { return v * 2; }
  volatile int k = twice(5);
  if (k != 10)
    return 0;
  __builtin_return(__builtin_apply((void (*)())sum, args, 16));
}
int main(void) { printf("%d\n", fwd(1, 2, 3, 4)); return 0; }
```

| build | output |
|---|---|
| hosts (gcc; clang has no nested functions) | `4321` |
| tcc -O0 | `-1051999844` |
| tcc -O1 / -O2 | `-1052018644` |

Judge: `o0`. Without the nested function (`out/aa_twice.c`) the output is right. Disassembly of `fwd` at -O0: the
`aa_twice` build stores `ip, r0..r3` into the block (`strd ip, r0, [r7, #8]` ...) right after `add r7, sp, #0`;
the `aa_nested2` build has no such stores, and `args` is computed as `r7 + 40` (offset 0, the frame top).

## Root cause

Pass: none (front end / codegen state). `gen_function` (`source/backend/generators/function.c:978-979`) zeroes
`func_save_apply_args` and `apply_args_offset` at the start of every function, including each nested one.
`finalize_nested_functions` (`source/backend/generators/regalloc.c:1177-1200`) runs `compile_nested_functions` and
afterwards restores `force_frame_pointer`, `need_frame_pointer` and `force_lr_save` (so r7 is still set up), but not
the two apply-args fields. The parent's prologue (`arm-thumb-frame.c:580`, `if (tcc_state->func_save_apply_args && ir)`)
and `tcc_gen_machine_builtin_apply_args_mop` (`arm-thumb-call.c`, reads `apply_args_offset`) then see 0.

Missing condition: the parent's `func_save_apply_args` / `apply_args_offset` must survive the compilation of its nested
functions.

## Regression lock

None.

## Likely fix

Save and restore `func_save_apply_args` and `apply_args_offset` in `finalize_nested_functions` next to
`saved_force_fp` (check `func_dynamic_sp` there too), or keep them in the function's `TCCIRState`.

**Fix complexity:** S
