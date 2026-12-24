# Partial loop unrolling (`ssa:loop_unroll_partial`)

`source/opt/ssa/loop/loop_unroll_partial.c`, flat IR, after
`ssa:iv_strength_reduction` (and so after `ssa:vectorize` and `ssa:sum_idiom`,
which take their loops first) and before `ssa:loop_bottom_test`.

## What it takes

An innermost loop of one of two shapes, its body one basic block with no
calls, no other branches and no inline asm:

```
bottom-tested:  S: body; TEST; JUMPIF cond -> S
top-tested:     S: [pre;] TEST; JUMPIF !cond -> exit; body; JUMP S
```

`TEST` is `CMP x,n` or `TEST_ZERO x` (`x != 0`).  `pre` is whatever a
top-tested header runs before its test -- the `n--` of `while (n--)`; it runs
on every trip and once more on the trip that leaves.

- A basic induction variable (BIV) `iv` is a VAR, TEMP or parameter of
  register width (INT32; on x86_64 also INT64), defined once in the loop, not
  volatile, its address not taken, stepped by a power of two at most 2^16 in
  one of three ways:

  ```
  A:  iv <- iv +- #s
  B:  T0 <- iv; ...; iv <- T0 +- #s
  C:  [T0 <- iv;] T1 <- iv|T0 +- #s; ...; iv <- T1     (ASSIGN or a register STORE)
  ```

  C is what the x86_64 IR makes of `*p++` on a parameter.  T0 is the trip's
  starting value and T1 the stepped one; the copies drop the chain
  instructions nothing else reads.
- The test reads the control BIV, its T0 or its T1, against `n`, an immediate
  or a register value nothing in the loop writes.  The value tested is the
  trip's starting IV plus `tdelta` (0 for T0, the step for T1, for the IV
  itself the step when the test follows its def).
- `cond` continues the loop while `x < n`, `<=`, `!=` (or the unsigned forms)
  for a positive step, `>`, `>=`, `!=` for a negative one.
- Every operand that names a BIV reads its value or dereferences it; every TEMP
  the body defines is defined once, read after its definition, and named nowhere
  outside the loop.  A `V <- mem [STORE]` body is refused (as in the full
  unroller).
- Volatile accesses: the first round's shapes (a CMP of the IV itself, no
  `pre`) unroll them -- the copies keep them in order and count, and bench
  float_math is a volatile store loop (1.16x gcc unrolled, 1.72x not); the
  other shapes leave such a loop alone.

Every other BIV of the loop (an IVSR pointer, a second counter) is handled the
same way as the control IV.  The loop's exit may be the function's epilogue
(a `void` copy loop at the end of a function).

Handled since 2026-11-27: `while (n--)`, `for (; n; n--)`,
`do ... while (--n)`, `do ... while (n--)` (`!=` only, below),
`while (n-- > 0)`, `while (--n)`, `for (; n > 0; n -= 2)`,
`while (s != e) *d++ = *s++`, `for (; p < e; p++)` and `p <= last` on
parameters, `*++p`, `while (p > lo) *--p`.

## The rewrite

```
    [TEST; JUMPIF !cond -> exit]      top-tested without pre, or a legacy bottom loop's entry test
    [E = iv + e; TEST E; JUMPIF !cond -> R]   the other shapes, unless cond is !=
    D = n - E         (E - n for a negative step; E itself counting down to 0)
    CMP D, #k*|s|; JUMPIF <u -> R     fewer than k trips left
    L = iv + (D & -(k*|s|))
U:  copy 0 .. copy k-1                 BIV reads at iv + c*s (+s after the BIV's def)
    iv += k*s (every BIV)
    CMP iv, L; JUMPIF != -> U
    [TEST iv + e; JUMPIF !cond -> exit]   bottom-tested only
R:  the original loop, the remainder
```

`E = iv + e` is the value a test in front of the first trip would read:
`e = tdelta` for a top-tested loop (the value its first test reads anyway), `e
= tdelta - s` for a bottom-tested one (0 when the test reads the stepped IV,
the first round's case).  The unrolled loop runs `(D & -(k|s|)) / |s|` trips,
never more than the original: for `<`/`<=` the entry test makes `D` the real
distance, a step that does not divide it rounds down, and for `!=` a zero `D`
goes to the remainder (an `!=` walk whose step does not divide the distance
never stops in the original either; the copies only cover a prefix of it).
The remainder continues from exactly the state the original loop would be in,
with its own test, so a failing entry test may go to it rather than to the
exit -- the shapes with `pre` must, since `pre` has to run once more (`n--`
leaves -1 behind).  A bottom test of the pre-step value (`do ... while (n--)`)
needs `iv - s`, which may wrap: only `!=` takes it, where a wrapped `D` of 0
just means the remainder runs everything.  A preheader guard
`CMP a,b; JUMPIF !cond -> exit` right before a bottom-tested loop that nothing
else enters stands in for the entry test (first-round shapes).

A constant start and bound give the exact trip count: under `2k` the factor
halves (or the loop is left alone), and for the first round's shapes a
multiple of `k` drops the preheader and the remainder -- the copies end with
the original test.

In the copies `X <- iv + #c` folds the offset into its immediate, the BIV copy
`T <- iv` becomes `T <- iv + #off`, and any other read gets a fresh
`t <- iv + #off`.  Body TEMPs are renamed per copy.  The unrolled and the
remainder back-edges carry `no_unroll`; `ssa:reroll` marks the loops it builds
the same way, so the two passes do not undo each other.

## Cost model

| | x86_64 | ARM (Cortex-M33) |
|---|---|---|
| default at -O2 | on (`-fno-unroll-loops` off) | off (`-funroll-loops` on) |
| factor 4 | body <= 6 instructions | never |
| factor 2 | body <= 16 | body <= 3 (kept BIV copies not counted) |
| live-in registers (vregs + symbol addresses + BIVs) | <= 10 | <= 4 |
| added instructions per function | 512 | 128 |

On ARM a kept BIV copy `T <- p` becomes `T <- p + #c` in the copies and then a
`[p, #c]` access, so the body count leaves it out; without that every
`*d++ = *s++` loop (two copies, a load, a store) missed the limit.

Never at -Os, never without `opt_loop_unroll` (`-fno-loop-unroll`), never
below -O2.  Debug builds read `TCC_UNROLL_FACTOR` (1 off, 2/4 forced),
`TCC_UNROLL_BODY`, `TCC_UNROLL_LIVE` and `TCC_UNROLL_TRACE` (each loop
taken, with its shape, or skipped, with the reason);
`TCC_DISABLE_PASS=ssa:loop_unroll_partial`.

## Measured

x86_64, tests/benchmarks x1000, best of 5 interleaved runs, geomean of
tcc/gcc -O2 over the 21 benchmarks that run >= 0.05 ms
([x86_64_target.md](../plans/x86_64_target.md#code-quality-2026-11-26)):

| build | geomean | float_math | stringsearch | array_sum | matrix_mul |
|---|---|---|---|---|---|
| neither | 1.049 | 1.66x | 2.01x | 0.40x | 2.60x |
| nested full unroll | 1.022 | 1.66x | 1.97x | 0.43x | 1.53x |
| + partial unroll (default) | 0.988 | 1.14x | 1.34x | 0.39x | 1.53x |
| partial, factor 2 everywhere | 0.994 | 1.28x | 1.54x | 0.38x | |
| partial, factor 4 everywhere | 0.997 | 1.14x | 1.34x | 0.41x | |

indirect_calls moved +18% in one A/B with byte-identical code 0x40 bytes
further on (layout); compile time of the IR corpus at -O2 is within noise
(+0-1%).

ARM, tests/ir_tests at -O2 against the same compiler with the pass off
(QEMU mps2-an505 with the RP2350 board-model plugin, `-icount`, whole
programs; .text summed over the corpus):

| ARM policy | .text | modeled cycles, geomean | slower by > 1% |
|---|---|---|---|
| factor 2, body <= 8, live <= 6 | +1.49% | -0.10% | 22 tests, mibench_crc32 +5.7% |
| factor 2, body <= 3, live <= 4 (`-funroll-loops`) | +0.73% | -0.09% | 12 tests |
| constant trip counts only, body <= 8 | +0.23% | -0.02% | 5 tests |

The wins are concentrated -- mibench_stringsearch -17.8%, bench_array_sum
-7.5%, bench_memcpy -4.6% -- and the losses are the unrolled loop's longer
live ranges (crc32 rematerializes two table addresses inside the loop) and
short loops paying the preheader.  Not worth +0.7% flash on every program, so
ARM keeps it behind `-funroll-loops`.

### Count-down and pointer shapes (2026-11-27)

x86_64: the tests/benchmarks objects are byte-identical before and after
(their loops were already taken, vectorized, or are not counted), so that
geomean does not move.  A kernel set of the new shapes (1003 trips, best of
5, gcc -O2 driver, both link orders give the same times):

| kernel | gcc -O2 | before | after |
|---|---|---|---|
| `while (n--) s += *p++` | 3.71 ms | 7.42 | 3.63 |
| `while (n-- > 0) *d++ = *s++` (bytes) | 14.6 | 29.5 | 14.9 |
| `while (s != e) *d++ = *s++` | 3.74 | 7.49 | 4.05 |
| `for (; p < e; p++) s += *p` (parameter p) | 3.74 | 4.04 | 3.56 |
| `while (p != e) *p++ = v` | 1.97 | 4.01 | 2.86 |
| `do s ^= *p++; while (--n)` | 3.54 | 7.43 | 3.61 |
| `for (; n; n--) h = h * 33 + *p++` | 43.7 | 58.3 | 58.1 (the multiply chain) |

IR corpus at -O2: 25 of 1170 objects change, .text +0.27% (the new tests
are 4 of them); compile instructions +0.19%.

ARM, the board model over tests/ir_tests (whole programs, .text summed):

| build | .text | modeled cycles, geomean | slower by > 1% |
|---|---|---|---|
| -O2 (the pass off; byte-identical to before) | 709,508 | | |
| -funroll-loops, first round's shapes | +1.10% | -0.10% | 12 tests |
| -funroll-loops, + the new shapes | +1.37% | -0.10% | 13 tests |
| -funroll-loops, + BIV copies free (the policy) | +1.41% | -0.10% | 13 tests |
| -funroll-loops, body <= 4 for every loop | +2.04% | -0.13% | 17 tests |

The corpus has few hot count-down or pointer loops, so ARM stays behind
`-funroll-loops`.  A kernel program of the seven loops above (20 rounds):
3.90M modeled cycles at -O2, 3.82M with the first round's -funroll-loops,
3.60M with the new shapes, 3.12M with BIV copies free, 2.44M with factor 4
on everything (.text 416 -> 636 bytes with the policy).
`ssa:decrement_to_zero` and `decrement_to_carry` run after this pass and
only see the remainder loops; their tests (904, 450) do not move.

## Full unrolling of nested loops

`ssa:loop_unroll` (the constant-trip full unroller) now also offers leaf loops
nested in another loop, capped at 8 trips and 64 unrolled instructions
(`IRLoop.depth` 2), not at -Os (`TCC_DISABLE_PASS=ssa:loop_unroll_inner`).
bench_matrix_mul's 4-trip `k` loop is the case.  ARM corpus .text +0.05%;
modeled cycles: matrix_mul -25%, 508_umaal_fusion -29%, bug_wyhash -29%, no
test slower.  With the outermost cap (16 trips) mibench_rijndael got 16 copies
of its init loop and ran 1.7% slower modeled, hence the 8.
