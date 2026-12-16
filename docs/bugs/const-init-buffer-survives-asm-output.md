# An inline asm output written to a const-init local array leaves its const_init buffer valid

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `decl_initializer_alloc`) · **Reported by:** claude-sonnet-5-5

## Summary
`decl_initializer_alloc` records the initializer bytes of a local array (at most 256 bytes) for vector constant
folding. An `asm` output operand that writes an element does not clear the buffer, so a later vector operation folds the
initializer value.

## Reproducer
`out/asmout.c` (ARM asm, output stated):
```c
// expect: 200 4
#include <stdio.h>
typedef int v4 __attribute__((vector_size(16)));
__attribute__((noinline)) void f(int k)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  __asm__ volatile("mov %0, %1" : "=r"(a[0]) : "r"(k));
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}
int main(void) { f(100); return 0; }
```

| | output |
|---|---|
| expected | `200 4` |
| tcc -O0, -O1, -O2, -Os | `2 4` |

Judge verdict `o0`. Control `out/asmctl.c` (no initializer, elements assigned one by one) is right at -O0; it is wrong
at -O1 and up, which is the known entry-store-ignores-asm-output-in-entry-block.md, another fault (`TCC_DISABLE_PASS=entry_store` makes
the control right).

## Root cause
Pass: none (front end vector constant folding).
- source/frontend/gen/init/alloc.c:927-937: creates the buffer.
- The buffer is cleared by `vstore` (store/vstore.c:275-297) and `gaddrof` (value/load.c:119-135). An asm output is
  emitted as `TCCIR_OP_ASM_OUTPUT` (source/frontend/tccasm.c, `asm_instr`, near 3314); the observed result shows that
  neither invalidation reaches the buffer.

Missing condition: an asm output must clear the const_init buffer of the object it writes.

## Regression lock
none

## Likely fix
In `asm_instr`, clear `const_init_valid` of every tracked local that overlaps an output operand.

**Fix complexity:** S
