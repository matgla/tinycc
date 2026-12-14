## Program (r2_1.c, 2 hits in this loop)
```c
// target: rcmp_can_drop - operand identity #5 - taken edge: different fused operand shifts become identical src1/src2 after barrel_shift_fusion
#include <stdio.h>

__attribute__((noinline)) int f1(unsigned a, unsigned n)
{
    if (a != (n >> 4)) goto L;
    if (a != (n >> 8)) return 2;
    return 3;
  L:
    return 1;
}

__attribute__((noinline)) int f2(unsigned a, unsigned n)
{
    if (a == (n << 3)) goto L;
    if (a == (n << 6)) return 2;
    return 3;
  L:
    return 1;
}

__attribute__((noinline)) int f3(unsigned a, unsigned n)
{
    if (a != (n >> 1)) goto L;
    if (a != (n >> 9)) return 2;
    return 3;
  L:
    return 1;
}

int main(void)
{
    printf("%d %d %d\n", f1(4, 64), f1(4, 256), f1(1, 16));
    printf("%d %d %d\n", f2(256, 4), f2(32, 4), f2(3, 4));
    printf("%d %d %d\n", f3(2, 2), f3(2, 512), f3(1, 2));
    return 0;
}
```

## Outputs
- correct (gcc, clang with ASan/UBSan, tcc -O0): '2 1 2\n2 1 3\n1 1 2\n'
- wrong: {"O1": "3 1 3\n3 1 3\n1 1 3\n", "O2": "3 1 3\n3 1 3\n1 1 3\n", "Os": "3 1 3\n3 1 3\n1 1 3\n"}
- irexec (the first pass after which the IR behaves differently on generated inputs): regalloc; 

## Passes disabled
- TCC_DISABLE_PASS=redundant_cmp -O1: still wrong: 'compile error'
- TCC_DISABLE_PASS=ra:redundant_cmp -O1: still wrong: 'compile error'
- TCC_DISABLE_PASS=ssa:redundant_cmp -O1: still wrong: 'compile error'
- TCC_DISABLE_PASS=flat:redundant_cmp -O1: still wrong: 'compile error'
- TCC_DISABLE_PASS=<every gated pass> -O1: still wrong: 'compile error'

## IR the front end wrote (what the passes start from)
```
(none)
```

## IR after the pass irexec blames
```
(none)
```

## IR right before and after the suspect pass (-dump-ir-passes=all; side tables are not printed)
```
(the suspect pass changed nothing visible, or it has no dump)
```

## The other hits of the loop
- r1_1.c: {"O1": "3 1 3\n1 3 3\n10 10 30\n", "O2": "3 1 3\n1 3 3\n10 10 30\n", "Os": "3 1 3\n1 3 3\n10 10 30\n"}
