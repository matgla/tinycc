# Tasks: features and redesigns, one file each

A bug has a report in [docs/bugs](../bugs/README.md); a change that is planned has a task here. A task says what has to be true
afterwards, not only what to write, and it is small enough for one branch. The reasons and the measurements stay in the plan it links to.

`scripts/bugdesk_tasks.py` works with them: `list`, `show NAME`, `check` (this format), `bench NAME` (makes the bench task),
`grade NAME [--tree DIR]` (hidden tests and suite on a tree), `run NAME` (a local model does it, up to the review), and without a
command a screen of all of it.

## Open tasks

From [opt_single_ssa.md](../plans/opt_single_ssa.md), in an order they can be done:

- [ssa-cfg-edit](ssa-cfg-edit.md) (L): edit the control flow in SSA form
- [ssa-mid-calls](ssa-mid-calls.md) (M): calls and symbol addresses before SSA
- [ssa-mid-memory](ssa-mid-memory.md) (M): memory forwarding into SSA
- [ssa-mid-propagation](ssa-mid-propagation.md) (L): the propagation group into SSA
- [ssa-mid-target](ssa-mid-target.md) (M): target fusions behind SSA
- [ssa-early-unroll](ssa-early-unroll.md) (L): unroll without leaving SSA; after ssa-cfg-edit
- [ssa-mid-dead-stores](ssa-mid-dead-stores.md) (L): one dead-store pass, in SSA; after ssa-mid-memory
- [ssa-rotate](ssa-rotate.md) (L): one pass that rotates loops, in SSA; after ssa-cfg-edit
- [ssa-licm](ssa-licm.md) (L): move invariants out of loops in SSA; after ssa-rotate
- [ssa-mid-aggregates](ssa-mid-aggregates.md) (L): aggregates before SSA or in it; after ssa-early-unroll, ssa-mid-memory, ssa-mid-dead-stores
- [ssa-rotate-rest](ssa-rotate-rest.md) (M): rotate the loops that stay tested at the top; after ssa-rotate
- [ssa-iv-strength](ssa-iv-strength.md) (L): counters in SSA: strength reduction; after ssa-rotate, ssa-licm
- [ssa-iv-exits](ssa-iv-exits.md) (M): exit tests of loops in SSA; after ssa-iv-strength
- [ssa-unroll-late](ssa-unroll-late.md) (M): reroll and the partial unroller in SSA; after ssa-iv-strength
- [ssa-one-form](ssa-one-form.md) (L): drop the second SSA construction; after all the others

## The format

`docs/tasks/<slug>.md`, from [TEMPLATE.md](TEMPLATE.md). The first lines are read by programs:

```
# <slug>: <what it does, in a few words>

**Status:** open · **Fix complexity:** L · **Depends on:** <slug>, <slug> · **Board:** no
**Plan:** [step 1](../plans/opt_single_ssa.md)
**Hidden tests:** 5 files, sha256 0123456789abcdef
```

- **Status:** `open`, or `partially done` with a section `## Done so far`. A finished task has no file: the last commit deletes it and its
  line above, and what was learned goes to the plan. **Depends on:** tasks that must be finished (deleted) first, or `none`.
- **Fix complexity:** `S` one place, `M` several functions of one area, `L` a new module or pass.
- **Board:** `required` when only cycles on the RP2350 can decide it. No hidden test and no QEMU count stands in for that.

Sections, in this order (`*` may be left out): **Goal**, **Interface*** (exact names and signatures: hidden tests call them), **Steps**,
**Done when** (each line can be measured), **Visible tests**, **Hidden tests** (what they look at), **Not in this task**, **Notes***.

## Visible and hidden tests

- **Visible** tests are in the tree and pass before the task starts. They hold what must not change: `loop_shapes_*.c` in `test_qemu.py`
  (made by `gen_loop_shapes.py`; also run with the blocks in another order), and `test_ssa_ratchet.py` (SSA forms per function, flat passes
  between them, length of loops, a program for every loop pass). The task adds its own; a ratchet that got better is lowered in the same commit.
- **Hidden** tests are outside the tree, in the bench directory (`tasks/<slug with _>/hidden`), and the implementer does not see them: other
  seeds of the same generator, and checks of the *Done when* lines. At least one fails before the task. The header has their count and
  checksum, so that a change of them shows. An implementer who finds out that one is wrong says so; it is not worked around.
- A hidden test may only ask for what *Goal*, *Interface* or *Done when* says. If it needs more, the task file is changed first.

## Doing one by hand

```
git worktree add ../tcc-<slug> -b feat/<slug>       # then build: make cross
scripts/bugdesk_tasks.py grade <slug> --tree ../tcc-<slug>
```

Commit, suites and gates as in the plan's section "What every step must pass".
