# Optimisations and -Wlifetime as theorems: inventory, obligations, plan

State: 2026-12-02, checks run on tinycc f60f77dd96.  Everything not in the next table is an inventory, not a verdict.  "Proved" is used only where a tool proved it.

## Results so far

| what | how | result |
|---|---|---|
| `ssa:vrp`, local rules | Z3 on 32/64-bit vectors, `tests/formal/vrp_rules.py` | every rule tried holds, except the induction step for a bound outside int32: **wrong code**, fixed in 8757238550 |
| `ssa:vrp`, which trip a fact is about | by hand, from the invariant in 2.3 | **wrong code**, also a dropped yasc bounds check, fixed in 8757238550 |
| all passes before physical registers | IR verifier and interpreter ([ir_checks.md](../ir_checks.md)) over ir_tests, tests2, c-testsuite, gcc.c-torture, MiBench, gcc.dg | **14 more wrong-code bugs**, all run on QEMU ([list](../bugs/README.md)); 28 reports not looked at yet ([queue](../bugs/queue_gcc_dg.md)) |
| register allocation to the emitters' IR | the same inputs on registers and slots | **1 more**, an array named by its end ([report](../bugs/frame-relayout-drops-array-named-by-its-end.md)); otherwise silent on ir_tests, tests2, gcc.c-torture, gcc.dg |
| `-Wlifetime`: null, borrowing, `out`, members through `inout` | 36824 programs, `tests/formal/borrow_core.py` | no error accepted at -O0 and -O2; correct programs rejected only for a relation of two variables (`p = q; if (q)`) |
| `-Wlifetime`: `*r` of `inout char *?owned *r`; a view of an ended block | the same, `--family target`; by hand | **not followed**: double frees and dangling views accepted ([1](../bugs/yasc-owned-target-of-parameter-not-followed.md), [2](../bugs/yasc-view-of-ended-block-accepted.md)) |
| `-Wlifetime`, two owned locals | all 29729 small programs against an exact oracle, `tests/formal/lifetime_core.py` | no wrong verdict at -O0, -O1, -O2 |
| `-Wlifetime`, two owned members, array elements, nested members; calls inlined or not | a sample of the same programs, `--shape all` | no error accepted; correct programs rejected for one reason, [report](../bugs/yasc-null-forgotten-by-move-of-member.md) |
| the same runs | | the lexer rejects `*?owned` at one file offset, fixed in 71e915d47e |

So the arithmetic and the lattice core are in good shape.  What breaks is the step from a fact to the thing it
is about: which loop trip, which memory, which path.  The obligations below are written for that step.

## 1. What "correct" means

**Optimisation.**  Let `[[P]](i)` be the observable behaviours of P on input i: calls, volatile accesses, result,
final reachable memory; undefined behaviour allows everything.  A pass T is correct when for all P, i:

    [[T(P)]](i)  is a subset of  [[P]](i)            (refinement)

**Analysis.**  With concretisation `gamma` (the concrete states an abstract value stands for), a transfer
function f# is sound when

    f(gamma(a))  is a subset of  gamma(f#(a))        (local soundness)

and the join is an upper bound.  Then the fixpoint is sound.  Termination needs a finite chain or a budget that
gives up towards "unknown".

**Checker.**  The concrete state of a place is uninitialised, null, owning or moved.  No false negatives: if
some execution reaches an error, it is reported.  No false positives: if a path that the checker considers
feasible is clean, nothing is said of it.  Both at once is possible only where the abstraction is exact: opaque
conditions and independent variables (there the fixpoint equals the union over all paths).  Elsewhere each rule
must say which side it gives up.

## 2. Optimisations

### 2.1 Inventory

One row per family of files.  Method: **L** local rule, Z3 or exhaustive; **A** analysis, local soundness; **S**
simulation, needs a written invariant and translation validation (2.4).

| family | files | method | what must hold |
|---|---|---|---|
| flat/scalar, ssa/scalar, flat/fusion | known_bits, value_tracking, fold, strength, narrow, sdiv_pow2, reassoc, gvn, sccp, barrel_shift, pack64, ... | L, A | identity on the full width, with the poison / nsw / shift-count conditions written out; a fused op reads its operands at the new position |
| ssa/cfg | vrp, branch, cmp_eq, switch_fold, dup_diamond, phi | A, S | 2.3: every fact names its instance; a removed edge loses its phi operands |
| flat/memory, ssa/memory | sl_forward, load_cse, copy_fwd, dse, sra, sret_nrvo, entry_store_prop, ptr_local_fwd, ... | S | no may-alias write, call, asm or volatile between def and use **on any path**; same width and extension; escape is a property of the whole function, not of the block |
| flat/loop, ssa/loop | licm, iv_strength_reduction, unroll (3), rotate, const_sim, vectorize, reroll, decrement_to_zero/carry, dead_loop, sum_idiom | S | trip count including 0, 1 and wrap; a hoisted op cannot trap, or is executed in every trip; exit values; loop = the header's whole natural loop |
| flat/dce, ssa/dce | dce, dead_*_store, uninit_ub, noreturn_*, infinite_self_recursion | S | the value is dead on every path (post-dominance, not linear order); UB-based folds only where C says so |
| flat/cfg, ssa string, flat/ipa | if_convert, jump_thread, abort_tail_merge; str_*; tu_func_summary, pure_via_sret | S | both arms speculatable; libc contract; a summary is an upper bound of the callee's effects, recursion and address-taken callees included |
| opt/ra, source/ir regalloc* | branch_thread, sinks, umaal/fma fusion, coalescing, scan, spill, phi resolution | S | allocation is checkable: every use reads the location holding its vreg (a verifier per function, no proof of the allocator) |

The pass names the timing and dump switches use are the strings `"ssa:..."`, `"ra:..."` and the entries of
`pipeline_table.c`; a per-pass table belongs in the same place as each pass is done.

### 2.2 Local rules

A rule is `precondition => conclusion` over bit vectors; `unsat(precondition and not conclusion)` is a proof for
all inputs of that width.  Add a control for each precondition: the rule without it must be refuted.  The known
weak point is transcription: the Python rule is a copy of the C.  Next step: small pure C functions (like
`sv_shift_range`, `sv_range_verdict2`) compiled into a harness and run on all values at 4 to 6 bits.

### 2.3 Facts about SSA names: the instance invariant

An SSA name in a loop is one value per trip.  A fact at block B speaks of the newest instance at B.  It may be
used for a value reached in another way only as follows:

| reached through | the fact may be used? |
|---|---|
| the same name, or copies and pure ops over it | yes |
| a non-loop phi's operand on its edge | yes (the phi's block dominates B) |
| a loop phi's back-edge operand | no: earlier trip.  Only a proof for every trip (hypothesis on the phi; `any_trip`) |
| a LOAD of a VAR, through its stores | no, unless nothing can redefine the stored name between store and load |
| a load from memory | only with the memory conditions of 2.1 |

Two of these rows have been wrong code (56d82ef237, and the open VAR report).  To make the mistake hard: a fact query
should take the block at which the instance was made, and answer "unknown" when that block is not known.
Queries that need this in vrp.c: `sv_operand_range`, `sv_same_value`, `sv_nonzero`, `sv_rel_holds`.

### 2.4 Global passes: validate each run, not the pass

Proving sl_forward or licm once and for all would take a verified compiler (CompCert's way) and is not
proposed.  Check each application instead:

1. **IR verifier** after every pass that changed something (debug builds): defs dominate uses, phi operands match
   predecessors, use counts match, btype rules, side tables (barrel shift, orig_index) point at live instructions.
   `source/ir/irverify.c` has the first part; use counts and side tables are open.
2. **IR interpreter**: run the function's IR before and after the pass on generated inputs, compare behaviours.  Built: `source/ir/irexec.c`. This
   names the guilty pass at once, with no bisect.  Memory is bytes plus an "undefined" bit, so that UB in the
   source is not a finding.
3. **SMT refinement** (Alive2's way) for loop-free functions and for loops unrolled to a bound, on the same
   before/after pairs.
4. Input: the test corpus, and all small programs of a grammar (as in part 3), which finds shapes that random C
   does not.  The VAR bug needs one store-only variable and one loop.

## 3. -Wlifetime

The state of a variable is a set of {uninit, owns, moved, null}; a join is the union.  The transfer functions are
distributive per variable, so on the core the analysis is exact, and it can be compared with an oracle for
equality.  The core run covers owned locals, free, use, move, reassignment, return, if/else and while.

Not covered; this is where the fixes of the last two weeks were:

| layer | obligation | recent fixes |
|---|---|---|
| operand -> place | injective: two operands give one path iff they name the same bytes | 07e37e94cc, 10bbb283d8, c8d142c21a, c22fc8debd, 226d9d1b2d |
| calls | what a call forgets covers what the callee may write, and no more | 25b8e786ef, f13567a4cf, 4b382a2e4b |
| inlining | the report of f is the same with a callee inlined or not | 9c2d57c19b, 2380b1eac4; open: yasc-null-fact-lost-after-inlined-null-check |
| borrows, takes, out | result outlives no source; the failed-status edge gives the argument back | 4b382a2e4b, 544e78ce52 |
| join of temps | `c ? move(a) : move(b)` moves each on its own edge | 7b1afadaaa |

`test_yasc_lifetime_shapes.py` (place x prefix x operation) already covers the first row for fixed operations.  The
plan is to cross it with the oracle: the same statements over a place instead of a variable, then calls with each
parameter kind, then nullness and borrows.  The inlining row needs no oracle: compile with and without
`noinline` and compare the reports.

## 4. Order

1. Fix the reports in `docs/bugs/README.md`, "found by the formal checks", each with its regression test. Done: two in
   `ssa:vrp` (8757238550), the yasc lexer (71e915d47e).
2. Done: `lifetime_core.py` in the suite (`tests/ir_tests/test_ir_checks.py`), with places and calls. `borrow_core.py`: nullness,
   borrows, `out` / `inout`. Open: `takes`, results that borrow, views of ended blocks, loops with an index.
3. Done: IR verifier and interpreter. Also done: calls inside a unit, the code after register
   allocation. Open: inline asm, aggregate stores, complex numbers, VLA (the largest groups of "unsupported"), and the
   machine code itself.
4. The function review, [../review/README.md](../review/README.md): a local model writes cards and runs counterexamples in a
   copy of the repository, a large model reviews in batches.
5. Instance-aware fact queries in vrp.c (2.3).
6. Z3 rules and width-reduced exhaustive runs for known_bits, value_tracking, fold, strength, narrow, sccp.

Limits: Z3 proves the transcribed rule, not the C code around it.  An exhaustive run proves nothing beyond its size.
Validation covers the programs that were compiled.  Together they are much stronger than fixing what use turns
up, but they are not a verified compiler.
