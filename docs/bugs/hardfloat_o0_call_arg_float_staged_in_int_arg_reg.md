# Hard float -O0: a float argument staged in an integer argument register is overwritten

**Status:** open · **Severity:** miscompile (wrong value passed) · **Found:** 2026-11-30 (writing tests/ir_tests/911_fp_contract_fma.c) · **Reported by:** claude-opus-5-5

## Summary

`-O0 -mfloat-abi=hard -mfpu=fpv5-sp-d16`: a call whose float argument is the
result of another call, followed by integer arguments, passes the wrong float.
The float result is moved out of `s0` into `r1`, then `r1` is loaded with the
next integer argument, then `s0` is set from `r1`. The callee sees the integer
argument's bits as its float parameter.

```c
int printf(const char *, ...);
static unsigned bits(float f) { union { float f; unsigned u; } x; x.f = f; return x.u; }
static void check(const char *w, float got, unsigned fused, unsigned unfused, int want)
{
  unsigned e = want ? fused : unfused;
  if (bits(got) != e) printf("%s: got 0x%08x want 0x%08x\n", w, bits(got), e);
}
volatile float v = 0.0f;
__attribute__((noinline)) float id(float a) { return a; }
int main(void) { check("x", id(v), 0x32800000u, 0, 0); return 0; }
```

prints `x: got 0x32800000 want 0x00000000`: `got` is `fused`'s value.

```
main (-ccompat -O0 -mfloat-abi=hard -mfpu=fpv5-sp-d16):
  bl     id
  vmov   r1, s0          ; the float result parked in r1 ...
  ldr    r0, [pc, #32]   ; "x"
  mov.w  r1, #0x32800000 ; ... which is the 3rd argument's register
  movs   r2, #0
  movs   r3, #0
  vmov   s0, r1          ; s0 = 0x32800000, not id()'s result
  bl     check
```

`-O1` and up, and softfp at every level, pass the right value. The base of
feat/fp-contract-fma (b75f8ea7fe) emits the same sequence; the FMA work does
not touch it.

## Reproducer

The program above with the QEMU harness:
`TCC_FLOAT_ABI=hard python run.py -c repro.c --cflags=-O0` in tests/ir_tests.
The `check` body matters: with a plain `printf` of `bits(got)` the arguments
are set up in a different order and the value survives.

## Root cause

Not investigated. The call-argument setup at -O0 (source/backend/arch/arm/
thumb/arm-thumb-call*.c) stages the VFP argument through a core register and
does not count that register as taken by the integer arguments set up after
it -- a parallel-move conflict between the GPR and VFP argument classes.
docs/bugs/hardfp-struct-arg-clobbers-staged-double-arg.md is the same family
(a staged argument clobbered by a later one).

## Workaround in tests

911_fp_contract_fma.c passes results to its checker as `unsigned` bits.
