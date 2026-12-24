# source/opt/engine/pass_timing.c

## `tcc_mp_sample`

- hash: 4ddb838f9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Reads /proc/mempeak and records the process peak byte count against the owner pass name (per-pass max table and global max with pass and function name); disables sampling if the file cannot be opened.

**Needs.**
1. buf is NUL-terminated before strstr/strtoul (n<=159).
2. p+19 stays inside buf (the literal is 19 chars, strstr matched it).
3. tcc_mp_tab index i is < TCC_MP_MAX whenever it is dereferenced.
4. owner pointer stays valid (it is stored, not copied, in tcc_mp_tab).
5. snprintf destinations are large enough or truncate safely.

**Checked by.**
1. line 63 and 59 (n<=sizeof buf-1, buf[n]=0).
2. line 64-67 (match of 19 chars implies NUL at or after p+19).
3. lines 74 and 80 (add only if count<MAX; use only if i<count).
4. callers pass string literals from pass_timing_begin/end (NOTHING enforces it in this function, but all call sites in the tree use literals).
5. lines 85-87 use snprintf with sizeof.

**Tried.**  Read only. (verifier) Not reachable under the judge: it runs only with TCC_MEMPEAK in the compiler's environment (a pragma cannot set it) and reads /proc/mempeak, which exists only on yasos; out/pt1.c and pt2.c did not run it.

**Open.**  unreachable: its only callers (pass_timing.c:184 tcc_pass_timing_begin, :201 tcc_pass_timing_end) test tcc_mp_on, which only pass_timing.c:99 sets, under getenv("TCC_MEMPEAK") at tcc_pass_timing_init:97: an environment variable of the compiler (no option or pragma sets it); and it reads /proc/mempeak, which only yasos has. Not examined: whether tcc_state->cur_func_sym->v is always a valid token index at every pass call.

## `tcc_pass_timing_init`

- hash: 860bf9ba04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lazily decides once whether pass timing, mempeak or alloc-trace is enabled from the environment and tcc_state->do_bench.

**Needs.**
1. Runs before any use of tcc_pass_timing_on (begin calls it first).
2. tcc_state may be NULL (checked).

**Checked by.**
1. pass_timing.c: tcc_pass_timing_begin line 177; pipeline_run.c line 180.
2. line 96 null-checks tcc_state.

**Tried.**  Diagnostic flag only, no effect on emitted code. (verifier) out/pt1.c (`#pragma comment(option, "-bench")` sets do_bench) and out/pt2.c (plain): same (6 of 9 lines; the TCC_MEMPEAK lines 99-101 not reached).

**Open.**  nothing

## `tcc_pass_clk_us`

- hash: b933f77c6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the current wall time in microseconds, or 0 if gettimeofday fails.

**Needs.**
1. Result only used as a difference for reporting.

**Checked by.**
1. NOTHING: wall clock is not monotonic, and on 32-bit unsigned long it wraps every ~71 min; the unsigned subtraction in tcc_pass_timing_end is still right modulo 2^32 for passes shorter than that; a backward clock step or a failure (0) gives a huge incl in reports only.

**Tried.**  Reasoned only; affects only printed timing numbers, never the compiled program. (verifier) out/pt1.c (-bench via pragma) ran it: same.

**Open.**  A monotonic clock would be more robust; not a miscompile.

## `tcc_pass_timing_record`

- hash: 5ec4f71fc2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds one pass's self/inclusive time, call count and change count to the per-name table, dropping new names beyond TCC_PASS_TIMING_MAX.

**Needs.**
1. tcc_pt_tab allocated before the strcmp loop reads it (loop runs only for i<count, so count>0 implies allocated).
2. name non-NULL (begin rejects NULL, so t->active implies non-NULL).
3. index i<MAX when written.

**Checked by.**
1. line 149 (count>0 only after line 158 allocation).
2. pass_timing_begin line 178 !name check, end line 198 active check.
3. line 153 overflow check before write.

**Tried.**  Read; no path found where the table is indexed out of range. (verifier) out/pt1.c (-bench via pragma) ran it: same (16 of 18 lines; the overflow 154-155 not reached).

**Open.**  nothing

## `tcc_pass_timing_begin`

- hash: 19fa26ad6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Initialises a timer, and if timing is on and no frame of the same pass is on the stack, pushes it, samples memory, resets the child-time accumulator and starts the clock.

**Needs.**
1. t fully initialised on every path so end is a no-op when inactive.
2. stack index < TCC_PT_STACK_MAX when written and read.
3. depth counted symmetrically with end.
4. child time saved/restored so nesting is accounted right.

**Checked by.**
1. lines 173-176 initialise before the early returns.
2. lines 180 and 185 bound the index; line 184 guards the read.
3. line 187 depth++ always paired with end's decrement (active=1).
4. lines 190-191 save/reset.

**Tried.**  Read; for depth > MAX the stack is not recorded (only reported times). (verifier) out/pt1.c (timing on, 18 of 20 lines) and out/pt2.c (timing off, early return): same.

**Open.**  nothing

## `tcc_pass_timing_end`

- hash: 68ebb30676
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stops an active timer, computes inclusive and self time, pops the depth, folds into the parent's child time and records the totals.

**Needs.**
1. Only acts when the matching begin activated t.
2. self = incl - children, not negative.
3. parent's child_us = saved + incl restored.
4. depth decrement matches begin.

**Checked by.**
1. line 198.
2. line 203 clamps.
3. line 204.
4. lines 205-206 (guarded >0).

**Tried.**  Read; a begun-but-never-ended timer skews only reported numbers. (verifier) out/pt1.c ran it with timing on (11 of 12 lines; the mempeak line 201 not reached): same.

**Open.**  Whether every begin has an end on all return paths of callers.
