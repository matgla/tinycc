# __builtin_bswap16 of a floating operand swaps its bit pattern instead of its value (every level)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp2`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
On the REV path `gen_bswap(2)` loads the operand into an integer register and retypes it as `unsigned int` without
converting it. A `float` operand is swapped as its IEEE bits: `bswap16(258.0f)` gives 0 instead of 513.
`bswap32` converts and is right. Found through `out/d.c` (judged `o0`).

## Reproducer
`out/bsw.c`:
```c
#include <stdio.h>
__attribute__((noinline)) unsigned bs(float a) { return __builtin_bswap16(a); }
__attribute__((noinline)) unsigned bs32(float a) { return __builtin_bswap32(a); }
int main(void) {
  printf("%u %u\n", bs(258.0f), bs32(258.0f));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc -O0, clang -O2) | `513 33619968` |
| tcc -O0, -O1, -O2, -Os | `0 33619968` |

258.0f = 0x43810000; REV gives 0x00008143, >> 16 gives 0.

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp2.c, `gen_bswap`, lines 222-240: for size 2 with bit ops,
a non-`VT_LLONG` operand gets `gv(RC_INT); vtop->type = uint32_type;` (233-234), skipping the `gen_cast(&result_type)`
the other paths do (244). A double operand presumably too (not run).
Missing condition: the operand is an integer type before it is only retyped.

## Regression lock
none

## Likely fix
Retype in place only for integer operands; for a floating (or other) operand `gen_cast(&result_type)` (unsigned short)
first, as the non-REV path does.

**Fix complexity:** S

## Second way
The same unconverted retype at source/frontend/gen/builtin/fp2.c:229-235 (`gv(RC_INT); vtop->type = uint32_type;`
for every non-`VT_LLONG` operand of `bswap16` with bit ops) is reached by a `char` / `signed char` value whose
register is not extended yet (the result of `--*p`, `*p = x`, `*p += x`, `++*p`) and by a `_Complex signed char`
operand (byte 1 holds the imaginary part). REV then moves those bits into the result.

With bit ops, `gen_bswap(2)` does `gv(RC_INT); vtop->type = uint32` instead of converting. For a `char`/`signed char`
value produced by `--`, `+=` or `=`, byte 1 of the register is not yet extended; for `_Complex signed char` it holds
the imaginary part. REV then moves that byte into the result.

```c
#include <stdio.h>
__attribute__((noinline)) unsigned pre(signed char *p){ return __builtin_bswap16(--*p); }
__attribute__((noinline)) unsigned asg(signed char *p, int x){ return __builtin_bswap16(*p = x); }
__attribute__((noinline)) unsigned cmpd(signed char *p, int x){ return __builtin_bswap16(*p += x); }
__attribute__((noinline)) unsigned uc(unsigned char *p){ return __builtin_bswap16(++*p); }
__attribute__((noinline)) unsigned cx(_Complex signed char z){ return __builtin_bswap16(z); }
int main(void){ signed char a=-128,b=0,c=127; unsigned char d=255; _Complex signed char z;
 __real__ z=-3; __imag__ z=5;
 printf("%x\n",pre(&a)); printf("%x\n",asg(&b,0x17f)); printf("%x\n",cmpd(&c,1)); printf("%x\n",uc(&d)); printf("%x\n",cx(z)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `7f00 7f00 80ff 0 fdff` |
| tcc -O0 (judge `o0`) | `7fff 7f01 8000 1 fd05` |

Programs: `out/e.c`, `out/h.c`, `out/i.c` (`bswap32(--*p)` and `unsigned short r = --*p` are correct).

Verified with `tcc_run` at -O0 and -O1 (same wrong output); gcc -O2 gives the host line.

The fix of the parent report (`gen_cast(&result_type)` before the retype for anything but a plain 32-bit integer or
pointer) covers this way too; its regression test should add the `--*p` and `_Complex signed char` cases.
