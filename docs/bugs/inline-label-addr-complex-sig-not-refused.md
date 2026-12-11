# The address-of-label expansion route does not refuse `_Complex`: a complex return loses its imaginary part, a complex parameter crashes codegen

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (sibling of the fix for `always-inline-complex-param-loses-imaginary-part.md`) · **Reported by:** qwen4-35b-a3b

## Summary

The same expansion branch in `source/frontend/gen/builtin/call.c` — `if (inline_fn && inline_fn->func_str &&
(has_addr_of_label || force_always_inline))` — expands an `inline` function whose body contains an
address-of-label (`&&label`) with no `_Complex` / `VT_VECTOR` signature test.  The `force_always_inline`
route now refuses such signatures (fix of `always-inline-complex-param-loses-imaginary-part.md`, test
`tests/ir_tests/1004_alwinl_complex_param.c`); the `has_addr_of_label` route still expands them, and two
shapes break at -O1, -O2 and -Os (-O0 is right, nothing is expanded):

- a **complex return type**: the expanded body's complex result loses its imaginary part (prints 0);
- a **complex parameter**: the compiler dies in codegen with
  `mach_make_hi_half: 64-bit REG operand has invalid r1=31 (r0=1) — register allocator must produce a valid pair`.

## Reproducer

Both shapes, run with `tests/ir_tests/run.py -c FILE --cflags=-O1` (QEMU):

```c
#include <stdio.h>

/* complex param, int return: crashes codegen at -O1/-O2/-Os */
static inline int lc1(_Complex int v) {
  void *a = &&L1;
  switch ((int)(long)a) { default: break; }
L1:
  return (int)__real__ v;
}

/* int param, complex return: imaginary part prints 0 at -O1/-O2/-Os */
static inline _Complex int lc2(int v) {
  void *a = &&L2;
  switch ((int)(long)a) { default: break; }
L2:
  _Complex int r;
  __real__ r = v; __imag__ r = v + 1;
  return r;
}

int main(void)
{
  _Complex int c;
  __real__ c = 7; __imag__ c = 8;
  printf("lc1 %d\n", lc1(c));
  printf("lc2 %d %d\n", (int)__real__ lc2(3), (int)__imag__ lc2(3));
  return 0;
}
```

gcc -O2 prints `lc1 7` / `lc2 3 4`.  tcc -O0 prints the same.  tcc -O1/-O2/-Os: `lc1` never finishes
compiling (the `mach_make_hi_half` error above, on the unchanged tree too), and with `lc1` removed `lc2`
prints `3 0`.  Both shapes behave identically on the tree before and after the always_inline fix.

## Root cause

Pass: none — the frontend's token-replay expansion (`has_addr_of_label` route), the wrong code is in the
first IR / the expansion's binding and return path, not in any IR pass.  Function: the expansion branch in
`source/frontend/gen/builtin/call.c` (about line 2880 after the always_inline fix), which the
`force_always_inline`-side refusal (`inline_sig_has_unbindable_type`, added next to the `func_alwinl`
decision) does not cover: that route's condition does not consult it.  The parameter-binding store drops
the components the same way (see the always_inline report's IR dump), and the complex return value goes
through a path the expansion's label handling mis-lowers (the `mach_make_hi_half` register-pair error for
the parameter shape).

Missing condition: **the `has_addr_of_label` expansion must also refuse a `_Complex` / `VT_VECTOR`
parameter or return type** — but note the comment there says expansion of an address-of-label body is
"required for correctness", so the refusal needs a decision about what such a function becomes instead
(a normal call is correct C; whether the label semantics survive that is for the fixer to check).

## Regression lock

None.

## Likely fix

Refuse the expansion when the callee's signature carries `VT_COMPLEX` / `VT_VECTOR`
(`inline_sig_has_unbindable_type` already exists), keeping the call; verify the `&&label` body still
compiles and runs as a normal function, or keep expansion only for the shapes proven correct.  Test: the
program above.

**Fix complexity:** M