# Starting the review

The instructions are the opencode skill [.opencode/skills/tinycc-review/SKILL.md](../../.opencode/skills/tinycc-review/SKILL.md);
the agent `tinycc-review` loads it. It writes cards, reports and the queue; compiler code only after a question.

## Run, in yasos.zig/libs/tinycc

The cards and reports are written in this tree only. The agent does not build here: it uses the `./armv8m-tcc` that is there.
Start opencode in `libs/tinycc` with `--agent tinycc-review`. `@tinycc-review ...` typed to the `build`
agent loads the skill at most: the agent's permissions do not apply.

```
opencode --agent tinycc-review                                                      # talk to it
opencode run --agent tinycc-review "review the next function of family ssa-memory"  # one card
opencode run --agent tinycc-review "work the queue: one line"                       # one alarm
for i in $(seq 10); do opencode run --agent tinycc-review "review the next function of family ssa-memory"; done
```

A new session for each card keeps the context small. The families are in [functions/README.md](functions/README.md), the
order is at the end of [README.md](README.md). Any other tool (zcode, ...): start it
in `libs/tinycc` and give it [SKILL.md](SKILL.md), which stands alone:

```
Read docs/review/SKILL.md and follow it. Review the next function of family ssa-memory.
Read docs/review/SKILL.md and follow it. Verify the card of source/opt/ssa/loop/dead_loop.c:rewrite_loop_exit_phis_guarded.
```

## Afterwards

`git diff` and `scripts/review_list.py --check` in `libs/tinycc`. What the second reader does: [README.md](README.md), "Who does what".

## A fix

Only when asked for, and in a worktree, because it needs a build. Cards are not written there.

In a tinycc checkout that has the submodules and a built `newlib_build`:

```
W=~/repos/tcc-review-fix; Q=tests/ir_tests/qemu/mps2-an505; N=$Q/libs/newlib/newlib/libc; G=tests/gcctestsuite/gcc-testsuite/gcc/testsuite
git worktree add -b review/fix $W
cp -r $Q/newlib_build $W/$Q/ && mkdir -p $W/$N && cp -r $N/include $W/$N/
mkdir -p $W/$G && cp -r $G/gcc.dg $W/$G/                       # the programs of the queue
cd $W && ./configure --enable-cross --extra-cflags="-DTCC_DEBUG=0 -O2 -DCONFIG_TCC_DEFAULT_FPU=ARM_FPU_RP2350" && make cross -j8
```
