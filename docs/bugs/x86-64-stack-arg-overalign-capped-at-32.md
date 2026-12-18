# x86_64: stack argument aligned > 32 (`aligned(64)`) is only 32-byte aligned at call

**Status:** open · **Severity:** correctness (ABI / alignment violation at every level) · **Found:** 2026-12-16 (review of `tcc_abi_classify_argument`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a struct argument with `__attribute__((aligned(64)))` (or `128`) is passed on the stack on x86_64, `tcc_abi_classify_argument` aligns `stack_off` to `arg_desc->alignment` (64), but `tcc_gen_machine_func_call_mop` realigns `%rsp` with a hardcoded `and $-32, %rsp` whenever `alignment > 16`. The argument's runtime address is therefore only guaranteed 32-byte aligned (`(uintptr_t)&b & 63 == 32` depending on caller stack depth).

## Reproducer
`out/t_abi_align64.c`:
```c
#include <stdint.h>
#include <stdio.h>

struct __attribute__((aligned(64))) Big64 { long a, b; };
static struct Big64 g_b64 = {11, 22};

__attribute__((noinline)) long stack_64(long r1, long r2, long r3, long r4, long r5, long r6, long s1,
                                          struct Big64 b, long s2)
{
  return r1 + r2 + r3 + r4 + r5 + r6 + s1 + b.a + b.b + s2 + (((uintptr_t)&b & 63) == 0 ? 1000 : -9999);
}

__attribute__((noinline)) long call_direct(void) { return stack_64(1, 2, 3, 4, 5, 6, 7, g_b64, 8); }

__attribute__((noinline)) long call_pad32(void)
{
  volatile long pad[4];
  pad[0] = 0;
  return stack_64(1, 2, 3, 4, 5, 6, 7 + pad[0], g_b64, 8);
}

int main(void) { printf("%ld\n", call_direct() + call_pad32()); return 0; }
```

| build | output |
|---|---|
| hosts (`gcc`, `clang` ASan/UBSan, `clang -O2`, `gcc -O2`) | `2138` |
| `x86_64-tcc -O0` (judge `o0`) | `-19860` |

## Root cause
Pass: none (x86_64 call codegen).
- `source/backend/arch/x86_64/x86_64.c:197` (`tcc_abi_classify_argument`): sets `align = arg_desc->alignment` (`64`) and aligns `loc.stack_off` to `64`.
- `source/backend/arch/x86_64/x86_64-gen.c:5023-5034` (`tcc_gen_machine_func_call_mop`): tracks only a boolean `over_align` for `alignment > 16`, allocates `-(tmp_base + 8 * ntmp + 31)`, and emits `emit_alu_imm(4, TREG_RSP, -32, 1)` (`and rsp, -32`), capping alignment at 32 bytes.

Missing condition: outgoing stack realignment in `tcc_gen_machine_func_call_mop` must compute the maximum alignment `max_align` across stack arguments and adjust/mask `%rsp` by `max_align - 1` / `-max_align` instead of `31` / `-32` (and account for alignments > 16 when `tcc_abi_classify_argument` computes `stack_off` and caller/callee stack alignment).

## Regression lock
none

## Likely fix
Compute `max_align` (maximum of `arg_desc(args[a]).alignment` for `TCC_ABI_LOC_STACK` args when `> 16`), subtract `tmp_base + 8 * ntmp + (max_align - 1)`, and emit `and rsp, -max_align` (using `emit_alu_imm` with `int32_t` mask `-max_align`).

**Fix complexity:** S
