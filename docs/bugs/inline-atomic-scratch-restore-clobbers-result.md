# Inline atomic: an operand's saved scratch is the result register, and the restore overwrites the result

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (review of thumb_inline_atomic_call) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With `-minline-atomics` and no free register, `thumb_inline_atomic_call` materialises an operand in a scratch that is
pushed (saved) and happens to be the register of the call's result. The loop writes the old value there, then
`mach_release_all` restores the saved value over it. The caller reads the stale value instead of the old one.

## Reproducer
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-minline-atomics")
#endif
#define NI __attribute__((noinline))
volatile int V=3; int L;
NI int pr(int *p,int *q,int n){
 int a=V,b=V+1,c=V+2,d=V+3,e=V+4,f=V+5,g=V+6,h=V+7,i=V+8,j=V+9,k=V+10,l=V+11,m=V+12,o=V+13,s=0;
 for(int t=0;t<n;t++){
  int z=0; if(__atomic_compare_exchange_n(p,&z,1,0,0,0)) s+=a; else s+=z;
  int y=0; if(__atomic_compare_exchange_n(q,&y,o,0,0,0)) s+=b; else s+=y;
  a+=b;b+=c;c+=d;d+=e;e+=f;f+=g;g+=h;h+=i;i+=j;j+=k;k+=l;l+=m;m+=o;o+=a; *p=t&1; *q=t&2;
 }
 return s+a+b*3+c*5+d*7+e*9+f*11+g*13+h*15+i*17+j*19+k*21+l*23+m*25+o*27;
}
int main(void){ int v=0,w=0; int r=pr(&v,&w,9); printf("%d\n",r); printf("%d %d\n",v,w); return 0; }
```
Program: `out/n.c` (judge `hit`; `out/m.c`, the same function with more callers, also `hit`). Output, first line
(second line `0 0` everywhere), re-run on QEMU (mps2-an505) at every level:

| build | output |
|---|---|
| hosts, tcc -O0 | 1223387 |
| tcc -O1 | 1234990 |
| tcc -O2, -Os | 1222410 |

Code at -O2 in the judge's QEMU build (first compare-exchange; r1 is the result). A plain `armv8m-tcc -O2 -c n.c`
(no qemu Makefile flags/includes) allocates differently and gets this site right, so look at the linked ELF:
```
str r1,[sp,#0]      ; save r1, use it for `desired`
movs r1,#1
str r2,[sp,#4]
mov r2,r1           ; the "copy" of desired
str r3,[sp,#8]
ldrex r1,[r0]       ; old value -> r1
cbnz r1, out
strex r3,r2,[r0] ...
out: ldr r3,[sp,#8]
     ldr r2,[sp,#4]
     ldr r1,[sp,#0]  ; overwrites the old value
cbz r1, ...          ; tests the stale value
```

## Root cause
No pass: code generation, `source/backend/arch/arm/thumb/arm-thumb-call.c:thumb_inline_atomic_call`.
The operands are materialised (lines 2733, 2769, 2798) with an exclude mask `used` that does not hold the result's
register, so `get_scratch_reg_with_save` may push it. `rout` is asked for only at line 2807. `mach_release_all`
(line 3003) then pops it after the result was written. The `fuse && (used >> rout & 1)` copy (line 2816) moves the
operand out of `rout` (the `mov r2,r1` above) but leaves the pending restore of `rout` in place; the saved scratches
then cancel the fusion (lines 2858-2861), and the loop's old value goes to `rout` (line 2830-2831).
The sequence is shown by the disassembly; which allocation call pushed r1 is read from the source (inference).

Missing condition: no scratch that is saved and restored around the sequence may be the result's register.

The load path (lines 2741-2757) has the same order (pointer first, result later); no program was found for it.

## Regression lock
None.

## Likely fix
When `dest_mop` is a plain register, exclude it from every scratch allocation made for the operands (a mask separate
from `used`, which line 2830 reads as "an operand sits in rout"). An operand that already lives in that register is
returned as it is, whatever the mask.

**Fix complexity:** S
