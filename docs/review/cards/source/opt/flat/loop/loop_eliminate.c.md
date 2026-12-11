# source/opt/flat/loop/loop_eliminate.c

## `try_eliminate_loop_symbolic`

- hash: bb59898b7a
- status: draft
- report: loop-elim-symbolic-compare-too-early.md, loop-elim-symbolic-drops-skip-path.md, loop-elim-symbolic-test-between-updates.md, loop-unroll-drops-final-counter-value.md, loop-elim-symbolic-guard-is-another-test.md, loop-elim-ignores-address-of-iv.md
- by: Claude Opus 5.5, 2026-12-02
- kind: rewrites

**Says.** A loop that only counts i from 0 up to n and adds a constant to one variable s (0 before it), behind the test `i >= n`,
leaves s = n > 0 ? n * step : 0, and nothing else of it is read later.

**Needs.**

1. The region is a natural loop, entered only through its header, and left only by the one exit test.
2. The body does nothing but the updates: no store, call, trap or volatile access, no other value that is read later.
3. i starts at 0, s at 0, on every path into the loop; each is updated once per trip, by a constant.
4. The limit is the same value in the guard, in every trip and in the new code; reading it is not an observable access.
5. At the exit test the number of updates of s is the value of i.
6. The limit has that value already where the new CMP stands.
7. Nothing between the new CMP and the SELECT writes the flags.
8. The guard's skipping edge reaches the same point as the loop's exit, with s = 0.
9. Nobody else reads the inits of i and s that are deleted: no read and no branch away between them and the loop.
10. Every IV that is not written back (i, and the other ones) is dead at the exit, on all paths, an outer back edge included.
11. `n * step` modulo 2^32 is the sum; signed compare; all 32 bits wide.
12. The new instructions inherit no annotation (barrel shift) of the ones they replace.
13. The guard tests `i >= n` itself: the same n as the loop, not shifted.
14. No call, store through a pointer or nested function reads or writes i or s.

**Checked by.**

1. `ssa/loop/loop_cand.c: lcs_cand_span` (149-159): all of the span are members and the header dominates them. One exit: the body
   check 65-96 refuses any other JUMPIF, SWITCH_TABLE and IJUMP; a JUMP out of the span would not be in the natural loop.
2. 65-96 whitelist. The copy at `def_idx - 1` is accepted with any destination (80-93): NOTHING says it is the copy-through temp.
   `iv_analysis.c: find_induction_vars_ex` refuses a volatile IV.
3. `find_induction_vars_ex`: one definition in the loop, the init reaches the header (the `is_jump_target` stop and the scan for
   branches past it); 44 for i, 182 for s. That scan knows only JUMP and JUMPIF; for IJUMP and SWITCH_TABLE only the
   `is_jump_target` flag is left.
4. In the loop: a write of the limit is refused by 65-96, unless the limit is an IV itself: NOTHING here, but an IV is a local
   variable, and `loop_exit_analysis.c: find_loop_exit_condition_op` (373-376) refuses a local variable as the limit (it is a
   STACKOFF lvalue). An accident: the day such a limit is accepted, this breaks. Guard against loop: 148 compares the vreg; a
   definition between the guard and the loop is NOTHING, see the guard report. Volatile: NOTHING for a parameter.
5. NOTHING. See the report.
6. NOTHING. See the report.
7. NOTHING. See the report.
8. NOTHING: 153 asks for a target behind the loop. See the report.
9. NOTHING. See the report.
10. 105-114: instructions behind the exit only, and only src1 and src2. An outer loop's read before the loop: NOTHING, see the
    report. The accumulator of an MLA, the fourth operand of an indexed access, a vreg used as a store's address: NOTHING.
11. Unsigned sum wraps, signed overflow is undefined; 62 takes TOK_GE only (TOK_UGE is refused);
    `find_induction_vars_ex` takes INT32 only.
12. CMP and SELECT: a fresh `orig_index` in `write_instr_at_nop` and `write_select_at_nop`. The MUL (206-214) keeps the guard CMP's
    `orig_index`: NOTHING; 46 tests the loop's CMP, not the guard's.
13. 148 compares vregs. A shift on the guard, or a new n behind it: NOTHING. See the guard report.
14. NOTHING in front of and behind the loop. See the address report. In the loop: the body check 65-96.

**Tried.**

- 2: `last = i;` as the last statement, read after the loop: the copy is a LOAD here, so the body check refuses it.
- 3: computed goto and switch into the middle, between the init and the guard, and into the body (6 functions): right, either not
  rotated or stopped.
- 4: limit a local that goes down by 1 in the loop (6 shapes): never taken, for the reason in 4.
- 4: `volatile int n` as a parameter: the loop is replaced and the n + 1 reads of `n` become 2. A volatile local is refused. No
  program output differs, so no report; it is wrong by C11 5.1.2.3.
- 10: i or s read after the loop as `x * y + i`, `p[k] = i`, `a[s] = ...`: right; the MLA is not there yet or the read goes through a TEMP.
- 11: steps 1, 2, 5, 7, -3, 65537, 1234567, -1, 240, n = 5 and -5: right. (0x7fffffff overflows: undefined.)

- 3: `switch` and `asm goto` past the init `i = 0`, with a limit n: right, the target is the guard, its `is_jump_target` stops the search.
- 2: `for (;;)` with a forward `if (i < n) goto x` inside: left alone; which test refused was not traced.

**Open.** 12: whether the MUL itself is ever emitted with the guard's shift (the program with a shifted guard is wrong before that matters).
The code after 224 is dead (185 returns before it). `try_eliminate_loop` in the same file shares the body check and the reader scan, deletes every JUMPIF after a
CMP of the IV before the loop, and adds no guard condition: see its card.

- verified: Claude Opus 5.5, 2026-12-03, in part: the two open points (shifted guard, limit assigned behind the guard) are bugs; need 14 was missing and is a
  bug. The four earlier reports were not run again.

## `try_eliminate_loop`

- hash: 86b8067207
- status: draft
- report: loop-elim-deletes-copy-of-iv.md, loop-elim-test-between-updates.md, loop-elim-removes-endless-goto-loop.md, loop-elim-ignores-address-of-iv.md, loop-elim-deletes-init-and-compare-before-loop.md, loop-unroll-deletes-user-preloop-guard.md, loop-unroll-drops-final-counter-value.md, iv-init-ignores-switch-and-asm-goto-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Replaces a counted loop whose body only updates induction variables by their final values; returns 1 if it did.

**Needs.**
1. The init of each IV is on every entry of the loop.
2. The branch taken as the exit test really leaves the loop.
3. The trip count is right for the condition, signedness, wrap and top/bottom test.
4. Every IV update is on the same side of the exit test.
5. Every instruction removed from the body has no effect other than on the IVs.
6. No IV is observed through its address or by a nested function.
7. No JUMP in the body skips an IV update or leaves the loop by another way.
8. Every later reader of an IV, in any operand position, gets the final value.
9. Readers of the IV on back edges, before the loop in instruction order, get the final value.
10. A deleted init has no other reader.
11. A deleted pre-loop CMP/JUMPIF is the loop's own dead guard.
12. Final values fit the operand type and NOP slots; the exit edge is kept.
13. Flags of the deleted CMP have no reader outside the loop.

**Checked by.**
1. iv_analysis.c: find_induction_vars_ex (jumps only; switch and asm goto are reported).
2. NOTHING (report: endless goto loop).
3. loop_exit_analysis.c: compute_trip_count; line 291.
4. NOTHING (report: test between updates).
5. Lines 299-343, but 321-337 do not check the ASSIGN's destination: NEW BUG.
6. NOTHING (report: address of IV).
7. Lines 346-356 test only backward targets below start: NOTHING for the rest.
8. Lines 375-384 look at src1 and src2 only: NOTHING for other positions (STORE dest, indexed base, extra operands).
9. NOTHING (report: drops final counter value).
10. NOTHING (report: deletes init and compare).
11. Lines 403-409 (not sufficient, reported).
12. iv_analysis.c: INT32 only; line 387; lines 422-447.
13. NOTHING.

**Tried.**
- 5: `x=id(i); i=i+1` (hit), other IV as source (hit), address-taken x (hit); `x=i++`, `x=i; i++`, `x=+i` (no difference).
- 7: nothing run.
- 8: pointer advanced in the loop then `*p=5` (same; p's init was not a constant, so it was no IV); `p->y=v` on a parameter (missed); `a[i]=v` after the loop (0 lines ran).
- 13: nothing run.
- 1, computed goto into the loop: two programs, function not reached.

**Open.**  Lines 346-356, 364-391, 395-413 and 422-447 did not run in any program that reported coverage (the hits give no
coverage). So the final-value writes, guard deletion and exit-jump restore are weakly exercised here. Condition 8 needs an IV
with a constant init that is read only as a store address; no such program was built.

