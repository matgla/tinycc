# ssa:dead_loop: a debug message without a flag, and a block number compared with an instruction number

**Status:** open · **Severity:** code quality, no wrong code known · **Found:** 2026-12-02 (verifying the card of `rewrite_loop_exit_phis_guarded`) · **Reported by:** claude-opus-5-5

## Summary

Two small defects in `source/opt/ssa/loop/dead_loop.c` found by reading. No program reaches either.

1. `rewrite_loop_exit_phis_guarded`, 745: `fprintf(stderr, "[DLOOPG] not enough slots ...")` is not behind `TCC_DBG_BLOCK`, so the
   user would see it on a correct program.
2. 808, and 639 in `try_kill_loop_body`: `body_first_block != exit_target /* never the exit block */` compares a block index with
   an instruction index. The block after the header is in the loop, so the test is not needed; when the numbers happen to be equal, the
   edge is not dropped and phis of the dead body keep an operand.

## Reproducer

None. For 1, loops with two to five candidates, also with constants defined before the loop, were tried. Each candidate has its own
assignment in the body, and NOPs keep their slots, so there is room.

## Root cause

See above.

## Regression lock

None.

## Likely fix

1: remove the message. 2: remove the comparison, or compare with `cfg->instr_to_block[exit_target]`.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: Delete one fprintf and one block-vs-instruction comparison in rewrite_loop_exit_phis_guarded and try_kill_loop_body in dead_loop.c.)
