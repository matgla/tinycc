# Inline asm output to a `scalar_storage_order("big-endian")` member via `"=m"` or `asm goto` crashes with internal error

**Status:** open · **Severity:** correctness (compiler internal error on valid code) · **Found:** 2026-12-22 (probing neighbours of `asm-output-sso-big-endian-internal-error.md`) · **Reported by:** muse-glimmer

## Summary
The `"=r"`/`"+r"` output to a big-endian member is fixed by redirecting
through a native-order temporary and storing back through `vstore()`.  Two
shapes still pass an `sso_reversed` lvalue straight into
`TCCIR_OP_ASM_OUTPUT` / `asm_operand_irop()` and hit
`error: internal: byte-reversed scalar_storage_order operand reached the IR unswapped`:
a memory (`"=m"`) output, and a register output of an `asm goto`.

## Reproducer
Every -O level:

```c
struct __attribute__((scalar_storage_order("big-endian"))) BE { int x; };
__attribute__((noinline)) static int f_m(int v) {
    struct BE s = { 0 };
    __asm__ volatile("str %1, %0" : "=m"(s.x) : "r"(v));
    return s.x;
}
__attribute__((noinline)) static int f_goto(int v, int take) {
    struct BE s = { 0 };
    __asm__ volatile("mov %0, %1\n\tcmp %2, #0\n\tbeq %l[L]" : "=r"(s.x) : "r"(v), "r"(take) : : L);
    return s.x;
L:  return -1;
}
int main(void) { return f_m(0x11223344) + f_goto(0x55667788, 1); }
```

## Root cause
Pass: none (front end / codegen).
`source/frontend/tccasm.c` (`asm_instr`) only redirects non-memory,
non-`asm goto` outputs.  For `"=m"` the asm writes the object itself (already
byte-reversed in memory, so no swap is wanted), but the ASM_OUTPUT marker
and the prolog's `asm_operand_irop()` still see the `sso_reversed` lvalue.
For `asm goto`, the output stubs store into the operand directly, so the
post-asm `vstore()` back-store used for the plain case does not run on the
label edges.

## Regression lock
none

## Likely fix
For `"=m"`: clear `sso_reversed` on the marker / address-only codegen
operand (the access names an address, not a value).  For `asm goto`: route
the stubs through the same temporary + `vstore()` back-store, or byte-swap
in `asm_gen_code`'s output write-back.
