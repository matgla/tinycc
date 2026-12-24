# Reviewing the compiler function by function

Goal: for every function that rewrites the program or decides a fact, the conditions it relies on are written down, and
each one is tied to the code that guarantees it. Both the compiler bugs and the checker bugs of the last months had the
same form: a rule that is right under a condition nobody tests.

| where | what |
|---|---|
| [functions/](functions/README.md) | all functions to review, by family; generated, do not edit |
| `cards/<source path>.md` | the analysis: what each function relies on and who guarantees it, one `## \`function\`` section each |
| [../bugs/](../bugs/README.md) | the work list: bugs. A card names its report and never describes the bug |
| [../plans/queue_gcc_dg.md](../plans/queue_gcc_dg.md) | alarms of the IR checks on gcc.dg that nobody has explained |
| [PROMPT.md](PROMPT.md) | how to start the review: the instructions are the skill `.opencode/skills/tinycc-review` |
| [../ir_checks.md](../ir_checks.md) | the IR verifier and interpreter, which test what the cards claim |
| [../plans/formal_checks.md](../plans/formal_checks.md) | the theory: refinement, soundness, Z3 |

## Commands

```
scripts/review_list.py                     regenerate functions/
scripts/review_list.py --next 10           what to review next: high and mid risk, at most 250 lines; --family ssa-memory, --low,
                                           --max-lines 5000
scripts/review_list.py --card FILE:FUNC    an empty card, with the body's hash
scripts/review_list.py --check             exit 1 when a card is stale or malformed
```

Tasks for review agents, with the context set up for them (`scripts/review_pack.py -h`; task texts in [tasks/](tasks/)):

```
scripts/review_pack.py func DIR --next 10    one function a directory; code.md also has the callees in other files, the
                                             meaning of the IR ops it names, the bug classes it is exposed to and the
                                             open reports about its file
scripts/review_pack.py group DIR -n 10       small functions of one file in one task, one judge for all of them
scripts/review_pack.py classes               the bug classes (one condition that failed in many reports), candidates
scripts/review_pack.py class DIR hidden-entry  one condition across the tree, 12 candidate functions a task
```

`scripts/review_pipeline.py eval --func FILE:F --func FILE:G prog.c` gives the lines run of each function from one
coverage compile; "missed" when none of them ran a quarter of its lines.

The hash covers the function's body without comments and white space. When the code changes the card becomes `STALE` and
the function is back on the list. The same happens when a report the card names is deleted: the bug is fixed, perhaps in
another function, and the analysis has to be read again.

## What has to be shown

The table's `kind` column is a guess by pattern; correct it in the card.

| kind | obligation | a good counterexample is |
|---|---|---|
| fact | the answer holds in **every** execution that reaches the asking instruction; "unknown" is always allowed | a path, loop trip or alias for which the answer is wrong |
| rewrites | every behaviour of the new code is a behaviour of the old code, for all inputs that are not undefined in C | a C program that prints something else at -O0 |
| reports | no report on a correct program (false positive); no silence on a wrong one within what the rule promises (false negative) | a small `.yc` or `.c` file |

For a rewrite, answer these in turn. Most known bugs failed one of them.

1. **Which instance?** In a loop a name is one value per trip. Is the fact about this trip?
2. **Which bytes?** Offset **and** width. An overlap that is not equality. (load-cse-partial-store)
3. **Who else writes?** A STORE, but also an ALU result put straight into a slot, a call, asm, an aggregate copy.
   (load-cse-slot-write)
4. **Every way out?** Jump to one past the end, falling off the end, `break`, `return` in the body, a call that does not
   return. (dead-pre-inf, ivsr-register-limit)
5. **Every way in?** The entry block has a predecessor that is not in the list. (cfg-entry-loop-header)
6. **Zero, one, wrap?** Trip counts 0 and 1; `n * size` and bounds past 32 and 64 bits. (sv_ind_vr, fixed in 8757238550)
7. **Signedness, width, extension, float bits.** Is the operand's type the value's type?
8. **Volatile, traps.** Does it move or duplicate something that can trap or be seen?

## Statuses

| status | meaning | who sets it |
|---|---|---|
| todo | no card | |
| draft | a card, not checked by anybody else | the local model |
| ok | every condition has a guarantee, and a second reader agrees (`- reviewed:`) | the reviewer |
| proved | as ok, and a tool proved the rule (Z3 file, exhaustive run): name it | the reviewer |
| STALE | the body changed after the card, or its report was closed | the script |

Whether the function has a bug is not a status. `- report: NAME.md` in the card names the open report, or says `none`; a
report needs a counterexample that was **run**. The tables show it in the column "open bug". A card with an open report
cannot be `ok`.

## Who does what

1. **The local model** works in `yasos.zig/libs/tinycc`, one family at a time, by the skill `tinycc-review`
   ([PROMPT.md](PROMPT.md)). It writes cards and reports there and nowhere else, and does not build there. Asked to fix a bug, it
   does so in a worktree, one commit per bug, test first.
2. **Machines** check everything it does, without a model: `review_list.py --check`, `scripts/ir_check.py` on the corpora,
   the normal test suite.
3. **The big model** comes after a family or about 50 cards. It reads every card with a report, and every fix, in full; of the `draft`
   cards all of high risk, and a sample of ten of the others. It looks for conditions the card does not list. When more
   than one card in ten of the sample misses something, the family goes back with the misses as examples in the skill.
   Only it sets `ok`.

A local model's "no bug" is weak evidence, its counterexample is strong: the program prints the wrong thing or it does
not. So prefer work whose result a machine can check.

## Functions too long for one sitting

A function over about 250 lines gets one card with a `### lines A-B: name of the rule` section per rule, each with its
own Needs / Checked by. Its status is the worst of them, and `ok` needs all of them. `--next --max-lines 5000` shows them.

## Order

Memory and loops first (`ssa-memory`, `flat-memory`, `flat-loop`, `ssa-loop`), then `ssa-cfg`, `flat-dce`, `ir` (the CFG
and SSA construction every pass trusts), `opt-analysis`, `lifetime`. A fact function comes before the rewrites using it.
