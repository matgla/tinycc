# A float HFA argument read from a member of a packed struct is loaded with VLDR (hard float): unaligned fault at every level

**Status:** open · **Severity:** correctness (runtime fault: unaligned VLDR, every level) · **Found:** 2026-12-10 (Sonnet review of `irop_type_size_align`) · **Reported by:** Sonnet 5.5 (Claude Code) (cause in the callers), claude-opus-5-5 (program, verification)

## Summary
With `-mfloat-abi=hard`, a homogeneous float aggregate passed by value goes into s-registers. When its source is in
memory, `emit_vfp_composite_arg` loads it with `VLDR` if `irop_type_size_align` says the type is 4-aligned, and word by
word through a core register otherwise. The type of a struct that is a member of a packed struct is still 4-aligned,
so VLDR reads the odd address and faults (VLDR has no unaligned form). The comment of that code names exactly this
case ("a packed one goes word by word") but tests the type's alignment, not the access's.

## Reproducer
`out/e1.c` (`// float-abi: hard`):
```c
// float-abi: hard
#include <stdio.h>
struct H { float a, b, c; };
struct __attribute__((packed)) O { char c; struct H h; };
__attribute__((noinline)) float take(struct H h) { return h.a + h.b * 2.0f + h.c * 4.0f; }
__attribute__((noinline)) float run(struct O *o) { return take(o->h); }
int main(void) {
  static struct O o = {1, {1.0f, 2.0f, 3.0f}};
  printf("%d\n", (int)run(&o));
  return 0;
}
```

| | output |
|---|---|
| gcc -O2, clang (ASan, UBSan), clang -O2 | `17` |
| tcc -O0, -O1, -O2, -Os (hard float) | no output, HardFault CFSR=0x01000000 (UNALIGNED) |

`run` at -O1: `adds r4, r0, #1; vldr s0, [r4]; vldr s1, [r4, #4]; vldr s2, [r4, #8]; bl take` (same at -O0 with an
extra `mov`). Judge verdict `o0`.

## Root cause
Pass: none (call lowering, hard-float ABI).
source/backend/arch/arm/thumb/arm-thumb-call.c:1668-1676 (`emit_vfp_composite_arg`): `irop_type_size_align(ctx->args[i],
&align)` gives the struct type's alignment (source/ir/tccir_operand.c:1102-1107), and `align >= 4` selects VLDR; the
operand's `underalign_hint` (packed member), which `struct_src_addr_aligned4` (arm-thumb-call.c:68-72) checks for the
core-register path, is not consulted.

Missing condition: VLDR may load a composite argument only when the source address, not only the struct type, is
4-byte aligned.

## Regression lock
none

## Likely fix
Take the word-by-word path when the source operand has `underalign_hint` set (`align >= 4 && !m->underalign_hint`, `m` being the arg's MachineOperand,
as `struct_src_addr_aligned4` does). Same shape as docs/bugs/byval-stack-struct-ldrd-packed-source.md (stack copy with
LDRD), but in a different function.

**Fix complexity:** S
