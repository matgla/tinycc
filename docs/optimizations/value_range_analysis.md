# Value-range analysis (`ssa:vrp`)

`source/opt/ssa/cfg/vrp.c`, -O1 and up (`-fvrp`), on both targets.  It is the
existing dominator-scoped range pass, extended (2026-11-26) with relations
between values, loop-phi induction and the rewrites that use them, and
(2026-11-27) with upper bounds: ranges from register compares, midpoints, and
symbolic bounds `a <= b + c` with their own loop induction.

## What it knows

Each 32-bit SSA value can carry a signed interval `[lo, hi]`, valid inside the
dominator subtree where it was learned (the domwalk's undo log restores it on
the way out).  Sources:

| source | example |
|---|---|
| constants, masks, shifts, narrow loads | `x & 255`, `x >>u 3`, `*(uint8_t *)p`, `LOAD_INDEXED` of a u8/u16 dest |
| zero extension, UBFX/SBFX | `(uint64_t)u`, bit-field reads |
| a dominating `CMP x,#c ; JUMPIF` | `if (i < 100)` |
| arithmetic on ranged operands | `a + b`, `a - b`, `x * k`, `x / k`, `x % k` |
| a dominating `CMP a,b ; JUMPIF` | `while (left <= right)` makes `right - left >= 0` |
| loop-phi induction | `for (i = 0; ...; i++)` makes `i >= 0` |
| a register compare's edge (11-27) | `i < n` puts i under `n.hi - 1`, n over `i.lo + 1`; `a <u b` with b in `[0, bhi]` puts a in `[0, bhi - 1]` |
| a phi whose every edge compares it against one w (11-27) | the rotated `for (i = 0; i < n; i++)` body: `i <= n.hi - 1` |
| a non-loop phi operand on its edge (11-27) | `if (x > 99) x = 99;` merges to `x <= 99` |
| loop-phi back edges' own compares (11-27) | the rotated latch `i + 1 < 128` bounds the next i |
| midpoints (11-27) | `x + (y - x) / 2`, `(x + y) / 2`, `(x + y) >> 1` of `x <= y` in `[x, y]` |

### Relations

`sv_rel_at` answers "does `a tok b` hold at block B" by walking B's dominator
path.  At each block C on it:

- C has a single predecessor P: P's closing `CMP a,b ; JUMPIF` decides the
  edge P->C;
- C is a merge: every incoming edge P->C must establish the relation itself,
  with C's phis mapped to their operand on that edge.  This is the rotated
  loop of the binary search: the body is entered from the guard
  (`left <= right`) and from the bottom test (`left <= mid - 1`, with the phi
  `right = mid - 1` on that edge).

Nothing here reads the walk's scoped state, so the same query is valid for
values the walk has not reached yet -- which the induction below needs.  The
operands must be single-def SSA values read as registers (no deref, no
volatile, no barrel shift on the compare).  An unsigned `a <u b` also follows
from `a <s b` when `a >= 0`.

### Upper bounds (2026-11-27)

**Register compares.**  `sv_enter` refines both registers of a dominating
`CMP a,b` by each other's range (`sv_refine_pair`); unsigned orders only over
non-negative ranges.  A merge block's phi gets the same from
`sv_seed_phi_rel`: the first incoming edge's compare names a candidate w (live
into the block), `sv_rel_merge` checks every edge, and a guard comparing the
phi's initial constant (`CMP #0,n`) matches the register that carries it
(`sv_op_is`).  An edge with no compare is accepted when both values are
constants (a folded guard).

**Ranges on an edge.**  A phi's operands come from predecessors whose subtrees
the walk has left, so their edge facts are out of scope at the merge.
`sv_range_on_edge` re-reads them: the scoped range (learned on the merge's
dominator path, so valid at the predecessor), then the compares on the
predecessor's own dominator path up to the first block that dominates the
merge, and the edge itself.  Non-loop phis use it for every operand, loop phis
for entry operands, and for a side the induction cannot prove, for the back
edges too: the latch's `i + 1 < 128` bounds the next i with no hypothesis
(loop values the walk has not reached contribute only their compares).

**Midpoints** (`sv_midpoint`): `x + (y - x) / 2^k` (DIV, SAR or SHR, separate
or fused as a barrel shift, sdiv_pow2's bias `t + (t >>u 31)` included) and
`(x + y) / 2`, `(x + y) >> 1`, with `x <= y` a relation where the span or sum is
computed, lie in `[x, y]` -- trunc and floor both stay inside.  Strict: with
`x < y` a span halved at least once and the floor sum are `<= y - 1`
(lower_bound's `hi = mid`).  The span and sum must not wrap (no `-fwrapv`).
Used for ranges, the constant induction and symbolic bounds.

**Symbolic bounds** `a <= b + c` (`sv_sym_le`, reads no scoped state):

- `a == b` (after register copies, `T <- V [LOAD]` included) with `c >= 0`;
- a relation on the dominator path (`sv_rel_at`);
- a's definition: `x +/- k` (no wrap), a midpoint's upper end, both arms of a
  SELECT; b's definition: `w +/- k`, a midpoint's lower end;
- a phi on either side: each edge's values (the other value live into the
  block, or a phi of the same block -- the pair moves together), the edge's own
  compare first; a loop phi under the hypothesis `a <= b + c` -- the induction
  counterpart of the constant one.  `hi <= n - 1` of `lo = 0, hi = n - 1;
  while (lo <= hi) { mid = (lo + hi) / 2; ... hi = mid - 1; }` follows: entry
  `n - 1`, back edge `mid - 1 <= hi - 1`;
- transitivity at the top: `a < w` on the dominator path, then `w <= b + c + 1`.

Budgets: 32 steps per query, 1024 per run, depth 10.  No proof is tried for a
compare that controls a loop (a header's test of its own phi, a latch's back
edge): decided always-true it would be an infinite loop, and those queries
were most of the cost.

### Signed overflow

A signed 32-bit ADD/SUB whose operands are not `is_unsigned` is assumed not to
overflow (C makes it undefined): an interval that leaves int32 is clamped
instead of dropped, and `b - a` with `a <= b` is non-negative.  `-fwrapv` and
`-fno-strict-overflow` (`opt_wrapv`) turn all of that off.  The sanitizers do
their checked arithmetic in the unsigned type (frontend/gen/op/ubsan.c), so
no check is ever folded through this assumption.

### Loop-phi induction

A loop phi's back-edge operands carry the previous iteration's value, so the
scoped ranges at the header say nothing about them (that mistake once folded
tccgen's `prev_tok == TOK_LAND`).  `sv_seed_loop_phi` instead proves a bound
by induction: take `L = min` (and `U = max`) of the entry operands' ranges,
assume every phi on the cycle stays `>= L`, and show each back-edge value does
too, by structural recursion over its definition (`x + c`, `x + y`, `x - y`
with a relation, `x >> k`, `x / k`, `x & k`, narrow loads, selects, inner
phis with their own hypothesis).  Values defined outside the loop use the
ranges in scope at the header, which hold throughout the loop.  The recursion
is capped at depth 12 and 64 steps per bound.

## What uses it

| rewrite | effect |
|---|---|
| `x / 2^n`, `x % 2^n` with `x >= 0` | `SHR`, `AND` (no `sdiv` / `idiv`) |
| `x op y` with y (after its barrel shift) always 0 | `x`: sdiv_pow2's bias `x + (x >>u 31)` of an `x >= 0` disappears |
| a pure def whose range is one value | that constant (the sign word `x >> 31` of a non-negative `(int64_t)x`) |
| LP64 `(ZEXT x << 32) >> 32` with `x >= 0` | the ZEXT: no `movsxd` for a non-negative index |
| `CMP` + `JUMPIF`/`SETIF`/`SELECT` | folded from ranges, relations or symbolic bounds (bounds checks included: `mid < n`) |
| `x % k`, `x / k` with `0 <= x < k` (11-27) | `x`, `0`: a constant k above x's range, an unsigned k >= 2^31, or a register k above x by relation or symbolic bound |
| min/max `CMP a,b ; SELECT` of a and b under a non-strict `a <= b` (11-27) | the arm picked when `a < b` (on `a == b` both arms are equal) |

The x86 backend now lowers ZEXT as a zero extension (`mov r32, r32`);
codegen passes it as an ASSIGN, which sign-extended a signed source.  GVN
merges equal widening copies on ILP32 (the zero high word the singleton fold
leaves).

## Measured (2026-11-27, upper bounds)

Against ced944cd6f:

- `-fsanitize=bounds`: the x86_64 benchmark objects keep 21 of 56 index checks
  (binary_search, sha, qsort, string, math: none left).  Isolated A/B (one
  object swapped, two link orders, best of 8): binary_search 0.70x / 0.79x,
  mibench_dijkstra 0.88x / 0.95x, strlen_scan and memcpy 0.84x, matrix_mul
  0.96x; qsort, array_sum and stringsearch move with layout either way.
- Plain `-O2` x86_64 benchmarks: only bench_bubble_sort changes (-2
  instructions, 0.002 ms) -- no measurable effect; the suite has no compare
  the new facts decide.
- ARM corpus (`tests/ir_tests`, -O1/-O2/-Os): 152 compiles in 54 files
  change, -571 instructions, none larger.  ARM QEMU instruction counts: -0.0025%
  at -O1, -0.0031% at -O2, -0.0027% at -Os; 34/34/32 tests faster, none slower
  (bug_dse_indexed_load_base_read -3.3%, 216_fuzz_loop_bound_remat_value_load
  -5.6%).
- Compile time (ARM cross on the unity sources, instructions): -O1 +1.14%,
  -O2 +1.06%, -O0 unchanged (first cut: +3.8%; see the budgets above).
- `ssa:cmp_offset_fold` folded `x - 1 < x` under `-fwrapv`; it now keeps only
  its equality folds there (test 949).

Tests: 943 (relations), 944 (midpoints), 945 (symbolic bounds), 946
(`x % k` below k), 947 (min/max), 948 (one negative per rule), 949 (`-fwrapv`).

Not done (upper bounds): narrow register parameters carry no range (an
`unsigned char` parameter is not assumed zero-extended); a parameter assigned in
the body is not renamed by SSA, so its compares bound nothing; the x86 partial
unroller rewrites a loop's exit to `!= n & -4` before VRP, so the unrolled body
loses `i < n`; ranges are not widened by a second walk (a header-tested loop's
phi has no upper bound at the header, only in the body).

## Measured (2026-11-26)

- x86_64 `tests/benchmarks`, isolated A/B (best of 8, both binaries back to
  back): binary_search 0.65x (1.66x -> 1.10x of gcc -O2), mibench_dijkstra
  0.89x, mibench_qsort 0.91x, matrix_mul 0.92x, mibench_sha 0.93x,
  mibench_rijndael 0.96x.  mibench_bitcount reads 4% slower with the same
  instructions (one `movsxd` became `mov`, the code after it one byte
  shorter).  The geomean over the 21 benchmarks >= 0.05 ms moved by 0.97x to
  0.99x across whole-suite runs, which swing ~8% on this host.
- ARM QEMU corpus (instructions retired): -0.025% at -O1 (77 tests faster, 1
  slower), -0.029% at -O2 (70/3) and -Os (69/2); bench_binary_search -8.0%,
  mibench_qsort -0.45%.  The slower ones are allocation noise in
  465_alive_share_regalloc (+1.4%), a fuzz test whose single-trip loop now
  folds into straight-line code (+56) and 509 (+2).
- Compile time (ARM cross on the tcc unity sources, instructions): +0.84% at
  -O1, +0.79% at -O2, -O0 unchanged.

Not done (first round): signed `%` / `/` by a power of two of an unknown-sign
dividend outside sdiv_pow2's reach (a variable dividend: still `sdiv`), IV
widening to 64 bits on x86 (the ZEXT is still one `mov`).  Upper bounds from
relations: done 11-27 (above).
