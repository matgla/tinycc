## Program (r1_1.c, 3 hits in this loop)
```c
// target: rcmp_can_drop - condition 4 (operand identity ignores barrel_shifts) - two 32-bit CMPs on the same vreg with different fused shift amounts are not the same comparison
#include <stdio.h>

__attribute__((noinline)) int f1(unsigned a, unsigned n)
{
    if (a != (n >> 4)) return 1;
    if (a != (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f2(unsigned a, unsigned n)
{
    if (a == (n >> 4)) return 1;
    if (a == (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f3(int a, int n)
{
    if (a > (n >> 4)) return 1;
    if (a > (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f4(unsigned a, unsigned n)
{
    if (a <= (n >> 4)) return 1;
    if (a <= (n >> 8)) return 2;
    return 3;
}

__attribute__((noinline)) int f5(unsigned a, unsigned n)
{
    if (a != (n >> 4)) return 1;
    if (a != (n >> 8)) return 2;
    if (a != (n >> 12)) return 4;
    return 5;
}

int main(void)
{
    /* f1(4,64): 64>>4==4 so first false, 64>>8==0 so second true -> 2 */
    printf("%d %d\n", f1(4u, 64u), f1(1u, 16u));      /* want 2 2 */
    printf("%d %d\n", f2(4u, 64u), f2(0u, 256u));    /* want 2 2 */
    printf("%d %d\n", f3(3, 64), f3(1, 16));         /* want 2 2 */
    printf("%d %d\n", f4(5u, 64u), f4(1u, 16u));     /* want 2 2 */
    printf("%d\n", f5(4u, 64u));                     /* want 2 */
    return 0;
}
```

## Outputs
- correct (gcc, clang with ASan/UBSan, tcc -O0): '2 2\n1 3\n2 2\n3 1\n2\n'
- wrong: {"O1": "3 3\n1 3\n3 3\n3 1\n4\n", "O2": "3 3\n1 3\n3 3\n3 1\n4\n", "Os": "3 3\n1 3\n3 3\n3 1\n4\n"}
- irexec (the first pass after which the IR behaves differently on generated inputs): regalloc; irexec: /home/mateusz/.cache/tinycc-review/jobs/report_3657873/r1_1.c:f2: after regalloc: input 180: returns 0x3, was 0x2 (at 5)

## Passes disabled
- TCC_DISABLE_PASS=redundant_cmp -O1: still wrong: '3 3\n1 3\n3 3\n3 1\n4\n'
- TCC_DISABLE_PASS=ra:redundant_cmp -O1: prints the correct output
- TCC_DISABLE_PASS=ssa:redundant_cmp -O1: still wrong: '3 3\n1 3\n3 3\n3 1\n4\n'
- TCC_DISABLE_PASS=flat:redundant_cmp -O1: still wrong: '3 3\n1 3\n3 3\n3 1\n4\n'
- TCC_DISABLE_PASS=<every gated pass> -O1: prints the correct output

## IR the front end wrote (what the passes start from)
```
=== irexec: f1 as the frontend wrote it ===
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if "=="
0003: RETURNVALUE #1
0004: JMP to 11 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if "=="
0008: RETURNVALUE #2
0009: JMP to 11 
0010: RETURNVALUE #3
=== irexec: f2 as the frontend wrote it ===
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if "!="
0003: RETURNVALUE #1
0004: JMP to 11 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if "!="
0008: RETURNVALUE #2
0009: JMP to 11 
0010: RETURNVALUE #3
=== irexec: f3 as the frontend wrote it ===
0000: T0 <-- P1 SAR #4
0001: CMP P0,T0
0002: JMP to 5  if "<=S"
0003: RETURNVALUE #1
0004: JMP to 11 
0005: T1 <-- P1 SAR #8
0006: CMP P0,T1
0007: JMP to 10  if "<=S"
0008: RETURNVALUE #2
0009: JMP to 11 
0010: RETURNVALUE #3
=== irexec: f4 as the frontend wrote it ===
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if ">U"
0003: RETURNVALUE #1
0004: JMP to 11 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if ">U"
0008: RETURNVALUE #2
0009: JMP to 11 
0010: RETURNVALUE #3
=== irexec: f5 as the frontend wrote it ===
0000: T0 <-- P1 SHR #4
0001: CMP P0,T0
0002: JMP to 5  if "=="
0003: RETURNVALUE #1
0004: JMP to 16 
0005: T1 <-- P1 SHR #8
0006: CMP P0,T1
0007: JMP to 10  if "=="
0008: RETURNVALUE #2
0009: JMP to 16 
0010: T2 <-- P1 SHR #12
0011: CMP P0,T2
0012: JMP to 15  if "=="
0013: RETURNVALUE #4
0014: JMP to 16 
0015: RETURNVALUE #5
```

## IR after the pass irexec blames
```
=== irexec: f2 after regalloc ===
0000: CMP R0(P0),R1(P1)
0001: JMP to 3  if "!="
0002: RETURNVALUE #1
0003: NOP 
0004: R0(T2) <-- #2 SELECT #3 [SELECT cond=0x94]
0005: RETURNVALUE R0(T2)
=== irexec: f3 after regalloc ===
0000: CMP R0(P0),R1(P1)
0001: JMP to 3  if "<=S"
0002: RETURNVALUE #1
0003: NOP 
0004: R0(T2) <-- #2 SELECT #3 [SELECT cond=0x9f]
0005: RETURNVALUE R0(T2)
```

## The other hits of the loop
- r1_8.c: {"O1": "3 1\n1 1\n4 1\n1 1\n2 1\n", "O2": "3 1\n1 1\n4 1\n1 1\n2 1\n", "Os": "3 1\n1 1\n4 1\n1 1\n2 1\n"}
- r1_2.c: {"O1": "3 3\n3 1\n3 1\n2 1\n1 3\n", "O2": "3 3\n3 1\n3 1\n2 1\n1 3\n", "Os": "3 3\n3 1\n3 1\n2 1\n1 3\n"}
