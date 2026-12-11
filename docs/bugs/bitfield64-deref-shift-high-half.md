# A 64-bit deref-operand shift pair is emitted in 32 bits and the high half of its result is left in the register it was in

**Status:** not a bug (closed 2026-12-05 by claude-opus-5-5) · **Severity:** none (the reproducer has undefined behaviour) · **Found:** 2026-12-03 (function review of gdcse_apply) · **Reported by:** MiniMax-M4


## Verdict: not a bug (2026-12-05)

The reproducer passes an `int` where `%llx` reads an `unsigned long long`. `b64.b` is a 20-bit bit-field, so the
integer promotions make `b64.b` and `b64.b + 0` an `int` (gcc agrees: `sizeof(b64.b + 0)` is 4 on both compilers).
A variadic `int` for `%llx` is undefined behaviour: on Arm `printf` reads the r2:r3 pair, tcc puts the right value 7
in r2, and r3 still holds the address of `b64`, the "high half" this report saw. gcc and tcc -O0 print 7 only because
r3 happens to be 0 there.

With the types right, tcc prints gcc's values at -O0, -O1, -O2 and -Os (`(unsigned long long)b64.b`,
`(unsigned long long)(b64.b + 0)`, `%x` of `b64.b + 0`, the other two fields). `-Wformat` reports all three
mismatching calls once `printf` is declared with `__attribute__((format(printf, 1, 2)))`; the reviewer's run used a
`<stdio.h>` without the attribute, so it was silent. The bench task made from this report (q9 bf64_shift) was dropped.

## Summary

The extract of a bit-field of a 64-bit unit is `T6 <-- GlobalSym(b)***DEREF*** SHL #24; T7 <-- T6 SHR #44`. Code
generation narrows the pair to 32 bits and hands the result to the call with only its low register written; the high
register of the argument pair still holds the address of the global. -O0 is right, -O1, -O2 and -Os are wrong, and the
values differ between the levels. The same shape fails with the read in an `ADD`.

## Reproducer

`~/.cache/tinycc-review/m4b/gdcse_apply/out/t13.c`:

```c
#include <stdio.h>
struct B64 { unsigned long long a:20, b:20, c:24; } b64;
int main(void)
{
  b64.a = 1; b64.b = 7; b64.c = 3;
  printf("%llx\n", b64.b + 0);
  return 0;
}
```

clang with ASan and UBSan, clang -O2, gcc -O2 and tcc -O0 print `7`; tcc -O1 prints `8000032000000007`, tcc -O2 and
tcc -Os print `700000000300`.

`~/.cache/tinycc-review/m4b/gdcse_apply/out/t14.c` prints seven values; the first two are wrong at -O1, -O2 and -Os
(`b64.b` as an argument and `b64.b + 0`), the other five are right: `700000700001 8000033800000007 7 7 7 7 7` at -O1 and
`700000000001 8000033800000007 7 7 7 7 7` at -O2 and -Os, against `7 7 7 7 7 7 7` for the hosts and tcc -O0.

-O1 code (`arm-none-eabi-objdump -d -M force-thumb` of the ELF the judge's build leaves in
`~/.cache/tinycc-review/m4b/gdcse_apply/out/b13b/t13.elf`), r3 holds the address of `b64`:

```
10000196: ldrd    r2, ip, [r3]          ; the 64-bit unit
1000019a: mov.w   r1, ip, lsl #24       ; the 64-bit SHL #24 done in 32 bits:
1000019e: orr.w   r1, r1, r2, lsr #8    ;   (high << 24) | (low >> 8)
100001a2: lsrs    r2, r1, #12           ; and the SHR #44 as a 32-bit shift
100001a4: mov     r1, r2
100001a6: ldr     r0, [pc, #16]         ; the format string
100001a8: bl      printf                ; r2:r3 = (7, address of b64)
```

The IR is right and unchanged from the input of `global_deref_cse` to `ra:redundant_cmp`:

```
0010: T6 <-- GlobalSym(b64)***DEREF*** SHL #24
0011: T7 <-- T6 SHR #44
0012: T8 <-- T7 [ASSIGN]
0013: PARAM1[call_0] T8
```

## Root cause

Not located beyond "code generation". It is not a pass that `TCC_DISABLE_PASS` names: none of the 185 names accepted by
`tcc_ir_opt_pass_disabled` changes the result of out/t13.c or out/t3.c at -O1 (sweep in
`~/.cache/tinycc-review/m4b/gdcse_apply/out/sweep_t13.txt` and `sweep_t3.txt`), and no pass rewrites the IR. The
narrowing itself is correct for the value; what is missing is the high half of the 64-bit result in the register pair the
consumer reads. `global_deref_cse` is not the cause: it needs two reads of one global and this program has one, and
`TCC_DISABLE_PASS=global_deref_cse` does not change the output.

Missing condition: when a 64-bit shift pair is emitted as a 32-bit computation, the high half of the 64-bit result must be
written (zero) in the register pair the consumer reads.

## Regression lock

None.

## Likely fix

Not located. The place to look is the lowering of a 64-bit SHL/SHR whose source is an lvalue operand, and the code that
stages a 64-bit value into a call's argument pair; the narrowing must either be undone or the high register written.

**Fix complexity:** M
