# Hard-float prologue moves float parameters over a double parameter before unpacking it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `ra_linear_scan`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `double` parameter arriving in `d0` is unpacked into a GPR pair at the end of the prologue. `float`
parameters homed to other VFP registers are moved immediately, so a move into `s0`/`s1` overwrites the
double before it is read.

## Reproducer
`out/hfprolog.c` (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`; hosts and tcc -O0 agree):

```c
// float-abi: hard
#include <stdio.h>
__attribute__((noinline)) double f(double a, float b, float d)
{
  float s = b;
  for (int i = 0; i < 4; i++) s += d * s;
  return a + s;
}
int main(void)
{
  printf("%.4f\n", f(1.5, 2, 0.25f));
  return 0;
}
```

| level | output |
|---|---|
| hosts, tcc -O0 | 6.3828 |
| -O1, -O2, -Os | 4.8828 |

The -O2 prologue of `f`:

```
vmov.f32 s0, s2        @ b
vmov.f32 s1, s3        @ d
vmov     r4, r5, d0    @ a, read after both halves were overwritten
```

`out/h1.c` and `out/h2.c` of the review (`f(double, float, double, float)`) are wrong the same way: `17.0898` for `18.5898`.

## Root cause
Pass: none (ARM prologue, no TCC_DISABLE_PASS gate). `source/backend/arch/arm/thumb/arm-thumb-frame.c: tcc_gen_machine_prolog` emits the
VFP-to-VFP parameter moves at once (lines 800-803) and defers the double unpack (collected at 768-781) to
after the GPR parallel move (emitted at 935-937). The linear scan (`ra_linear_scan`) hands out s0/s1 from instruction 0 because
`a` lives in GPRs; that is legal only if the prologue reads `d0` first.

Missing condition: every incoming VFP register must be read before a parameter move writes it.

Checked at verification in a scratch copy of the tree: with the VFP-to-VFP moves collected and emitted after the unpack
loop, hfprolog.c, h1.c and h2.c match the hosts at every level.

## Regression lock
none

## Likely fix
Unpack VFP-arriving doubles (and store VFP-arriving spilled parameters) before any move into a VFP
register. The VFP-to-VFP moves are also emitted one by one, not as a parallel move; check that at the same
time (not reproduced).

**Fix complexity:** S
