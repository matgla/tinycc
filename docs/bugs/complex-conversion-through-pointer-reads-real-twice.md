# Converting a `_Complex` read through a pointer takes the real part for both parts

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verifying the card of `cfw_clobbers`) · **Reported by:** claude-opus-5-5

## Summary

`*o = *a` with a `_Complex` of another element type on each side stores the real part into both parts when the source is read through
a pointer. Wrong at every level, -O0 included.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) void f(_Complex long long *a, _Complex double *o) { *o = *a; }
__attribute__((noinline)) void g(_Complex int *a, _Complex double *o) { *o = *a; }
__attribute__((noinline)) void h(_Complex float *a, _Complex double *o) { *o = *a; }
int main(void)
{
  _Complex long long a; _Complex int b; _Complex float c; _Complex double o[3];
  __real__ a = 1; __imag__ a = 2; __real__ b = 3; __imag__ b = 4; __real__ c = 5; __imag__ c = 6;
  f(&a, &o[0]); g(&b, &o[1]); h(&c, &o[2]);
  for (int i = 0; i < 3; i++) printf("%d %d ", (int)__real__ o[i], (int)__imag__ o[i]);
  printf("\n"); return 0;
}
```

`1 2 3 4 5 6` with gcc -O0 and clang -O0 (`-fsanitize=undefined,address` silent); `1 1 3 3 5 5` at -O0, -O1, -O2 and -Os.

## Root cause

From the IR of a function that starts with `d = *a;` (`_Complex long long *a`, `_Complex double d`), -O2:

```
0001: PARAM0[call_0] T0***DEREF***
0002: CALL GlobalSym(717) --> ?131070        real part
0003: PARAM0[call_1] T0***DEREF***           imaginary part: the same address
0004: CALL GlobalSym(717) --> ?131070
```

`source/frontend/gen/store/vstore.c:638-641`, "Convert imag part": `vtop->c.i += src_elem_size` moves a `VT_LOCAL` or symbol lvalue, but for
an lvalue whose address is in a register `c.i` is no offset and the addition is lost. That this line is the cause is read from the code and
the IR, not confirmed with a changed compiler.

Missing condition: **the source lvalue is a local or a symbol, so that `c.i` is its offset**.

## Regression lock

None.

## Likely fix

For a source whose address is in a register, take the address, add `src_elem_size` and dereference again. The other places that
reach the imaginary part with `c.i +=` were not checked. Test: the program above.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The "Convert imag part" block in vstore.c (c.i += src_elem_size) must handle a register-held source address; local fix.)
