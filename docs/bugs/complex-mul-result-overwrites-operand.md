# Complex multiplication: the result's slot is an operand's slot

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/pr30172-1.c, test4`. Wrong code, every level, -O0 included.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) _Complex double f(double x, double y) { return (x + y * 1.i) * 1.i; }
int main(void)
{
  _Complex double z = f(2, 3);
  printf("%d %d\n", (int)__real__ z, (int)__imag__ z);
  return 0;
}
```

Expected `-3 2 (gcc)`; prints **`-3 -3`**.

## What happens

```
T10 <-- T6 FSUB T9                    the real part of the product
StackLoc[-24] <-- T10 [STORE]         the slot that still holds the left operand
PARAM0[call_4] ?slot                  reads the left operand for the imaginary part
```

## The condition that is missing

The frontend's multiplication of complex values writes the real part before it has read both parts of the operands for the imaginary one, into a temporary slot (`get_temp_local_var`) given back too early. Condition: the result slot is disjoint from both operand slots, or all four products are computed before the first store.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: the complex multiply in frontend/gen/op/complex.c (res_loc from get_temp_local_var, around the mul helper) must either compute all four products before the first store or use a slot disjoint from the operand slots, which touches how operands are materialised into ?slot temporaries.)
