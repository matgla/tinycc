# `*p = __builtin_setjmp(buf)`: the store after the resume label goes through a pointer register that the longjmp clobbered

**Status:** open · **Severity:** correctness (miscompile, wrong code at every level) · **Found:** 2026-12-11 (Sonnet review of `tcc_gen_machine_setjmp_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the result of `__builtin_setjmp` goes straight to memory through a pointer, `tcc_gen_machine_setjmp_mop` puts
the pointer in a caller-saved register before the setjmp sequence. It then does the store (`mach_writeback_dest`) after
the resume label. A `__builtin_longjmp` restores only r4-r11, SP and FP, so on the longjmp path the store uses whatever
that register holds. The 1 is written to a wrong address and `*p` keeps its old value.

## Reproducer
`out/d1.c` (also `out/c3.c`, which has the same `g`):

```c
#include <stdio.h>
static void *jb[5];
__attribute__((noinline)) void jump(int n){ if(n) __builtin_longjmp(jb,1); }
__attribute__((noinline)) int g(int n,int *out){
  *out = __builtin_setjmp(jb);
  if(!*out) jump(n);
  return *out+7;
}
int main(void){
  int o=0;
  printf("%d\n", g(1,&o));
  printf("%d\n", o);
  return 0;}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `8` / `1` |
| tcc -O0 | `7` / `0` |
| tcc -O1, -O2, -Os | `696262678` / `0` |

The judge's verdict is `o0`. The other levels were run on QEMU through the judge's `tcc_run`. `out/c3.c` at -O0 runs
the `f` part twice and then takes a HardFault.

Disassembly at -O0 (`r0` = `out`, loaded before the sequence):
```
44: ldr   r0, [sp, #0]
... r4-r11 -> area, FP/SP/resume address -> buf ...
86: mov.w r1, #0
8a: b.w   92
8e: mov.w r1, #1        ; resume label
92: str   r1, [r0, #0]  ; r0 is not restored by longjmp
```
-O1: `mov r1, r4` before the sequence, then `str r2, [r1, #0]` after the label (r1 is not restored).

## Root cause
Pass: none (codegen of the setjmp machine op).
source/backend/arch/arm/thumb/arm-thumb-call.c:5370 (`mach_get_dest_reg`) prepares the destination, and its base for a
deref dest, before the label. 5393 (`mach_writeback_dest`) stores through that base after the label, on the normal path
and on the longjmp path.
Missing condition: anything the code after the resume label reads must survive a longjmp, so it must be in r4-r11 or
be computed again after the label.

## Regression lock
none

## Likely fix
If `dest` is not a plain register, compute its address again after the label (reload the pointer from its slot). Or
have the IR lowering always give the setjmp result to a fresh temp and store it with a separate STORE.

**Fix complexity:** S
