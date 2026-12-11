# `__atomic_load`/`__atomic_exchange` of a 4-byte struct or `_Complex short` returns a broken value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_internal_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
gen_internal_call types the helper's return register with the atomic's own type.  A struct-typed register value is
then used by vstore as the ADDRESS of the struct; a `_Complex short` takes the narrow-integer path (line 345,
`VT_BTYPE == VT_SHORT`), is retyped VT_INT and loses its imaginary half.

## Reproducer
`out/sload.c` (seq_cst load, helper `__tcc_ax_lda4_5`):

    struct __attribute__((aligned(4))) S { short a, b; };
    static struct S g = {3, 4};
    __attribute__((noinline)) void f(struct S *p) {
      struct S r = {0, 0};
      __atomic_load(p, &r, __ATOMIC_SEQ_CST);
      printf("%d %d\n", r.a, r.b);
    }

hosts: `3 4`; tcc -O0: `0 0`.  `out/sxchg.c` (`__atomic_exchange_4`): hosts `3 4` / `5 6`, tcc -O0 `0 0` / `5 6`.
Code for the load: `lda r0,[r0]; mov r1,r0; ldr r2,[r1]` (the contents are dereferenced).

`out/cplx.c` (`_Complex short`, aligned 4): hosts `5 6 5 6`, tcc -O0 `5 0 5 0`.  The load half is this bug
(`lsls/asrs #16`, then 0 stored as imag); the store half is atomic-aggregate-operand-not-passed-as-integer.md.

The judge reports "o0": -O0 itself differs from the hosts.  tcc -O1 prints the same (verified 2026-12-07), so every
level.  out/s4.c (same pattern, acquire/seq_cst loads and exchange of `struct {short a, b;}` and `struct {signed char c[4];}`)
also prints `0 0` for every load, and exits with status 1.

## Root cause
Pass: none (front end; shown by the -O0 code above). source/frontend/gen/expr/atomic.c: gen_internal_call, lines 331-352
(dest typed CT at 334, PUT_R_RET at 343, the narrow retype at 345-351).
Missing condition: CT must be a scalar that a return register can hold as a value; a struct or complex CT is neither.

## Regression lock
none

## Likely fix
In gen_internal_call (or its atomic callers) return struct/complex results as an unsigned integer of the same size,
store it to a temporary local and push that as an lvalue of CT.  At least exclude VT_COMPLEX at line 345.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_internal_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The relaxed path makes no helper call: inline_atomic_access does `gv(RC_INT)` on a struct lvalue, and the later
vstore treats the register as the struct's address.

## Reproducer
`out/srel.c` (as out/sload.c with `__ATOMIC_RELAXED`): hosts `3 4`, tcc -O0 and -O1 `0 0` (judge: "o0"; -O1 verified
2026-12-07).
Code: `ldr r0,[r2]; mov r1,r0; ldr r2,[r1]`.

## Root cause
Pass: none (front end). source/frontend/gen/expr/atomic.c: inline_atomic_access, the `order == 0` load branch, lines
85-92 (`gv(RC_INT)` at 92); the result then reaches parse_atomic's `vstore` (line 547) typed as the struct.
Missing condition: the type loaded with gv must be a scalar.

## Regression lock
none

## Likely fix
Load through the unsigned integer type of the same size for a struct or complex atom (or only inline scalars).

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_atomic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The generic builtins accept any object type. For a struct the loaded word (a register value) is typed as the
struct, and the final `vstore` into `*ret` treats that value as the struct's address: it memmoves from there.

## Reproducer
Programs: `out/l4.c`, `out/l1.c`, `out/x4.c` (hosts replace the builtin with the plain access, to need no libatomic).

```c
#include <stdio.h>
struct q { short a, b; };
static struct q g = {3, 4};
__attribute__((noinline)) void rlx(struct q *p, struct q *r) { __atomic_load(p, r, __ATOMIC_RELAXED); }
__attribute__((noinline)) void acq(struct q *p, struct q *r) { __atomic_load(p, r, __ATOMIC_ACQUIRE); }
int main(void) {
  struct q x = {0, 0}, y = {0, 0};
  rlx(&g, &x);
  printf("%d %d\n", x.a, x.b);
  acq(&g, &y);
  printf("%d %d\n", y.a, y.b);
  return 0;
}
```

Judge verdict `o0`:
- l4.c: hosts `3 4 / 3 4`, tcc -O0 `0 0 / 0 0`.
- l1.c (1- and 2-byte struct): hosts `7 / 8 9`, tcc -O0 `16 / 194 0`.
- x4.c (`__atomic_exchange`, helper call): hosts `3 4 / 5 6`, tcc -O0 `0 0 / 5 6`.
- s4.c (struct loads after release/relaxed stores): the loads print `0 0`, then the program exits with status 1.

tcc -O1 gives the same wrong output for l4.c, l1.c (`16 / 224 0`) and x4.c (verified 2026-12-07): every level.

-O1 code of `rlx` (acq is the same after `lda`):

    ldr r2, [r0]; mov r0, r1; mov r1, r2; movs r2, #4; bl __aeabi_memmove

## Root cause
Pass: none (front end; the memmove from the loaded value is in the -O1 code above).
`source/frontend/gen/expr/atomic.c`. `parse_atomic` line 509 sets `ct = *atom` for any type.
Relaxed load: `inline_atomic_access` lines 89-92 `gv`s a struct. Ordered load: line 76
`gen_internal_call(name, 1, atom)`. Exchange: line 537 `gen_internal_call(buf, ..., &ct)`. The result then reaches
`vstore` (line 547) as a struct held in a register.

Missing condition: a non-scalar atomic object must be moved as an unsigned integer of its size, not as a value of
its own type.

## Regression lock
None.

## Likely fix
In `parse_atomic`, when `atom` is a struct or union (also complex or other non-integer types of a matching size),
use the unsigned integer type of `size` for the operand loads, the call or access, and the store into `*ret`
(retype the `l`, `s` and atomic pointers). Keep the source alignment: a 2-byte-aligned 4-byte struct must not
become an access that faults.

**Fix complexity:** M
