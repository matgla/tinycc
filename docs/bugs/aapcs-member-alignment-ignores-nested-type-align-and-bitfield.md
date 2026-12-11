# AAPCS argument alignment ignores an aligned member type and a `long long` bitfield: struct passed in the wrong registers

**Status:** open · **Severity:** correctness (miscompile, ABI mismatch with arm-none-eabi-gcc / AAPCS) · **Found:** 2026-12-10 (Sonnet review of `compute_aapcs_member_alignment`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`compute_aapcs_member_alignment` (tccir_operand.c) gives the doubleword-alignment of a struct argument as the max over
its members, recursing into a struct-typed member. Three structs whose alignment is 8 (tcc's own `_Alignof` says 8
for all three) get 4, so tcc passes them from the next free register instead of an even one:
1. a member whose *type* carries `aligned(8)` (`typedef struct { int a; } __attribute__((aligned(8))) A; struct S { A a; };`);
2. a nested struct member whose struct type is `aligned(8)` (`struct S { int a; struct { int b; } __attribute__((aligned(8))) in; };`);
3. a `long long x:3` bitfield (`struct S { long long x:3; };`; gcc notes "parameter passing ... changed in GCC 9.1").

For `int f(int a, struct S s, int b)` arm-none-eabi-gcc 15 -O1 puts `s` in r2:r3 and `b` at `[sp]` (case 3 and 1),
or `s` in r2, r3, `[sp]`, `[sp+4]` and `b` at `[sp+8]` (case 2, sizeof 16). tcc puts `s` in r1:r2 (r1, r2, r3, `[sp]`)
and `b` in r3 (`[sp+4]`), on both the caller and the callee side, so every call across a gcc/tcc boundary (libc,
assembly, separately compiled code) passes the wrong arguments.

## Reproducer
Callee in top-level asm per AAPCS returns `b`; the caller in C passes `(1, s, 77)`. Stated output: `77` (checked
against arm-none-eabi-gcc 15.2 -O1, whose `run` stores `b` to `[sp]` / `[sp, #8]`).

`out/aapcs_typedef_aligned_member.c` (also `out/aapcs_bitfield_ll.c` with `struct S { long long x:3; }` and
`s = {1}`, and `out/aapcs_nested_aligned_sp8.c`, whose callee reads `[sp, #8]`):

```c
#include <stdio.h>
typedef struct { int a; } __attribute__((aligned(8))) A; struct S { A a; };
__asm__(".syntax unified\n.thumb\n.global callee\n.thumb_func\ncallee:\nldr r0, [sp]\nbx lr\n");
int callee(int a, struct S s, int b);
__attribute__((noinline)) int run(int a, int b) { struct S s = {{5}}; return callee(a, s, b); }
int main(void) { printf("%d\n", run(1, 77)); return 0; }
// expect: 77
```

| | typedef_aligned_member | bitfield_ll | nested_aligned_sp8 |
|---|---|---|---|
| stated (gcc ABI) | `77` | `77` | `77` |
| tcc -O0 | `5` | `1` | `-2147482092` |
| tcc -O1, -O2, -Os | `268456976` | `268456976` | `1` |

The judge's verdict is `o0` for the first two; all levels run with `tcc_run`. (`out/aapcs_nested_aligned.c`, whose
callee reads `[sp]`, states a wrong expectation: under gcc `[sp]` holds the third word of `s`, so it is not used.)
Callee side: `int f1(int a, struct S s, int b){return b;}` compiles at tcc -O0 to `mov r0, r3`; gcc to `ldr r0, [sp]`.

## Root cause
Pass: none (ABI classification, front end of the IR).
`source/ir/tccir_operand.c: compute_aapcs_member_alignment`, lines 1176-1180: a struct-typed member contributes only
the recursive max of its own members (an `int`: 4); the `aligned(8)` of the member's struct type is neither in that
recursion (which by design ignores the top-level struct's own attribute) nor in `f->a.aligned` (line 1197, only an
attribute on the member declaration). Cases 1 and 2.
Case 3: the function returns 4 for `struct { long long x:3; }` (seen with gdb on armv8m-tcc: one call from
`tcc_ir_param_abi_desc`, return value 4), although the bitfield branch (1181-1187) asks `type_size` of the declared
type; why the member's type gives 4 there is not located (inference: the bitfield's stored type is not `long long` at
that point).
The va_arg twin `compute_aapcs_natural_alignment` (source/frontend/gen/type/size.c:33, used at primary.c:1562) has
the same code (by reading, not run).

Missing condition: a struct-typed member counts its type's full alignment (gcc's DECL_ALIGN: the type's `aligned`
included, packed excepted), and a bitfield counts its declared type's alignment.

## Regression lock
none

## Likely fix
For a struct-typed member take `max(recursive, type_size alignment of f->type)` unless packed (gcc's field alignment
is the type's alignment), and find which type the bitfield member carries when this runs. Make
`compute_aapcs_natural_alignment` and `compute_aapcs_member_alignment` one function so caller, callee and va_arg agree.

**Fix complexity:** M
