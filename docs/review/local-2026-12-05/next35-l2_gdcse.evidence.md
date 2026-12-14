## Program (r1_3.c, 6 hits in this loop)
```c
// target: gdcse_apply - condition 2 - computed-goto entry reaches later use without first
#include <stdio.h>

static int g = 0x1234;

__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}

int main(void)
{
    printf("%d %d\n", f(0), f(1));
    return 0;
}
```

## Outputs
- correct (gcc, clang with ASan/UBSan, tcc -O0): '4713 52\n'
- wrong: {"O1": "4713 4713\n", "O2": "4713 4713\n", "Os": "4713 4713\n"}
- irexec (the first pass after which the IR behaves differently on generated inputs): None; 

## Passes disabled
- TCC_DISABLE_PASS=global_deref_cse -O1: still wrong: '4713 4713\n'
- TCC_DISABLE_PASS=ra:global_deref_cse -O1: still wrong: '4713 4713\n'
- TCC_DISABLE_PASS=ssa:global_deref_cse -O1: still wrong: '4713 4713\n'
- TCC_DISABLE_PASS=flat:global_deref_cse -O1: still wrong: '4713 4713\n'
- TCC_DISABLE_PASS=<every gated pass> -O1: still wrong: '4713 4713\n'

## IR the front end wrote (what the passes start from)
```
(irexec cannot run this function)
```

## IR after the pass irexec blames
```
(none)
```

## The other hits of the loop
- r2_5.c: {"O1": "-3 -3\n", "O2": "-3 -3\n", "Os": "-3 -3\n"}
- r2_2.c: {"O1": "13980 13980\n", "O2": "13980 13980\n", "Os": "13980 13980\n"}
- r2_3.c: {"O1": "13980 13980\n", "O2": "13980 13980\n", "Os": "13980 13980\n"}
- r2_4.c: {"O1": "765 765\n", "O2": "765 765\n", "Os": "765 765\n"}
- r2_6.c: {"O1": "11 11\n", "O2": "11 11\n", "Os": "11 11\n"}
