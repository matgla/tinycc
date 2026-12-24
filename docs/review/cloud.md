# From a review pack to the shared tree

How a review pack, run in the cloud (GLM, MiniMax) or locally (next35), ends up as cards and bug reports in the
shared tinycc tree. USER 2026-12-06: written out explicitly, path by path.

**Local runs are verified and committed by Qwen3.8-Flash-Next, automatically** (USER 2026-12-06: the verifier is
Flash-Next, not Opus). `/review -n N` reviews the next N packs of the batch. When all N are done,
`scripts/bugdesk_verify.py` does steps 2 and 3 below by itself:
- checks every pack (paths, both loops' coder rounds, verdicts, a report for every loop with hits);
- writes each pack's card, verifies every report against its evidence, and files the accepted ones (a new report and
  its README line, or a second-way section). A report that is the same bug as one filed earlier in the run is not
  filed twice;
- reworks, once, a pack it does not accept (incomplete, or a report rejected): each loop's coder gets 2 more rounds
  with the verifier's reasons, a rejected report is written again with the reason (the old one stays as
  `report.rejected.md`), and the pack is verified again. `rework.md` in the loop dir marks it reworked;
- writes the run's report `docs/review/local/<time>.md`;
- regenerates the lists and commits the named paths on `deliver/readonly`.

An incomplete pack, a rejected report or a commit that could not be made goes into the run's report and becomes a red
notice under the bug desk's tabs. The commit is not made when the tree is on another branch, or when a path it would
commit holds someone else's uncommitted change. `--no-commit` skips the whole step. The cloud packs still go through
steps 2 and 3 by hand.

## The places

| what | where |
|---|---|
| the shared tree | `~/repos/yasos.zig/libs/tinycc` (the tinycc submodule of yasos.zig) |
| the branch everything is merged to | `deliver/readonly` in that tree. Another session combines it into `mob`. Never commit to `mob`; never push. |
| cards | `docs/review/cards/<source path>.md`, e.g. `docs/review/cards/source/opt/ssa/scalar/setif_or_taut.c.md` |
| bug reports | `docs/bugs/<slug>.md`, one line for each in the index `docs/bugs/README.md` |
| review lists (generated) | `docs/review/functions/*.md`, from `scripts/review_list.py` |
| cloud sandboxes | `~/.cache/tinycc-review/glm5b` (GLM-5.4), `m4c` (MiniMax-M4); `kimi31` (Kimi K3.1 Pro) is retired (2026-12-07), its packs stay |
| a cloud pack | `<sandbox>/grp_<file>__<first function>_<count>/` (group) or `<sandbox>/<file>__<function>/` (one function): `TASK.md`, `code.md`, `functions`, `judge`, `card.md` (the agent fills it in), `out/*.c` (its programs), `*.md` (its draft reports) |
| the agent's log | `<sandbox>/<pack>.jsonl`, `.err`; start, end and rc in `<sandbox>/run.log` |
| the cloud queue | `~/.cache/tinycc-review/cloud-queue.json`, runner log `cloud-queue.log`, unit `bugdesk-cloud` |
| a local loop | `~/.cache/tinycc-review/fsec/<setup>/<pack>` and `<setup>-l2/<pack>` (loop 2): `paths.md`, `out/`, `fsec/r*.verdicts`, `report.evidence.md`, `dedup.md`, `report.md` |
| a triage batch | `~/.cache/tinycc-review/triage/<time>.list` (the packs, in order), `<time>.md` (scores), `<time>-packs/` (its group packs), `<time>.done.md` (what a local run of it found) |

The tools are in this branch's `scripts/` (bug desk: `bugdesk.py`, `bugdesk_review.py`, `bugdesk_cloud.py`,
`bugdesk_reports.py`; the judge: `review_pipeline.py`; cards: `review_merge_cards.py`). The pack maker and the lists are
the shared tree's `scripts/review_pack.py` and `scripts/review_list.py`.

## 1. Run

- Triage, then the batch: `/triage [--family F] [-n 20] [--groups 10]` in the bug desk chat, then `/review` (local,
  next35) or `/review glm|minimax`. On the command line: `bugdesk_review.py triage ...` and
  `bugdesk_review.py run [--list BATCH] [--to TARGET]`. With no `--list`, `run` takes the newest triage batch.
- Without triage: `s` in the bug desk monitor (`glm 3`, `glm 2 mid`, `minimax 4 low ssa-loop`), or
  `bugdesk_cloud.py add PROVIDER N [--risk R] [--family F]`. These make N group packs that repeat no function a
  sandbox already has.
- Triage and `/review` skip functions out of the judge's reach: no plain-C program that gcc and clang accept runs them
  (yasc modules, GNU nested functions, paths behind flags the judge does not pass). `scripts/review_reach.py` measures
  this on tests/tests2 and tests/ir_tests with the coverage compiler (`~/.cache/tinycc-review/reach.json`, rebuilt with
  the compiler); the verifier marks such a pack incomplete without a rework.
- The cloud runner starts at most 2 GLM and 3 MiniMax packs at once.
- When a plan's usage limit is hit, the runner waits until the reset time the error names (an hour if it names none)
  and queues the pack again.
- A finished pack is `review` in `bugdesk_cloud.py list` and in the monitor ("for review").
- A local batch goes through every pack, both loops each. A loop with hits gets:
  - the evidence (`report.evidence.md`);
  - the duplicate check against the open reports (`dedup.md`: duplicate, second-way or new);
  - `report.md`: a whole report for a new bug, a section to append for a second way, or a note for a duplicate.

Nothing so far has touched the shared tree.

## 2. Re-judge (cloud packs by hand; local runs: bugdesk_verify.py with Flash-Next)

The agent's verdicts and the local pipeline's reports are claims. For every hit:

1. Run the program again with the pack's `judge` (`<pack>/judge <pack>/out/X.c`). A `hit` must show again.
   - `same`, `missed`, `unclean` or `rejected` is not a bug.  `error` (tcc refuses a program the hosts build, or
     crashes / hangs) is one since 2026-12-10 (USER): a rejects-valid report, unless the refusal is by design.
   - A program with UB, or one that reads uninitialised memory, is not a bug (the judge runs it under clang UBSan/ASan).
2. Find the pass: `TCC_DISABLE_PASS=<name>` makes the output right, or the judge's irexec names the stage
   (`TCC_IR_EXEC=200`). Bisect with `scripts/bisect_opt.py` when neither says it.
   - A `-f` switch that makes it right (e.g. `-fno-indexed-memory`) points at the flat pass behind it.
   - The pass irexec names can be a stage after the real one (`compact_nops_pre_slfwd` comes right after the flat fusions).
3. Look for it in `docs/bugs/`: the same pass or function, and the same missing condition. Decide:
   - **duplicate**: nothing to write. If the pack's card names the bug, its `- report:` line gets the existing slug.
   - **second way**: the same missing condition in a shape the report does not show. A `## Second way: ...` section
     goes at the end of the existing report.
   - **new**: a new report.
   - **rejected**: the program is wrong, or the pass is innocent. Note it in the card's `Tried.`, no report.
4. A local `report.md` or the agent's draft report is a starting point. Check every line against what step 1-2 showed:
   the outputs, the -O levels, the pass, the line numbers.

## 3. Write into the shared tree

All in `~/repos/yasos.zig/libs/tinycc`, on `deliver/readonly`:

1. **New report**: `docs/bugs/<slug>.md`.
   - The slug says what goes wrong, e.g. `memmove-global-fwd-ignores-call-result`.
   - Layout as in `docs/bugs/README.md` "Format": the status line (`**Status:** open · **Severity:** ... · **Found:**
     <date> (<how>) · **Reported by:** <model>, claude-opus-5-5`), then Summary, Reproducer (C or IR, the -O levels,
     right and wrong output), Root cause (file:function, the missing check), Regression lock, Likely fix.
   - Then add one line to `docs/bugs/README.md`, at the end of the review reports' list: the line before
     `## Open reports — code-size corpus gaps`. Form:
     `- [<one-line summary>](<slug>.md) (-O1 up)`.
2. **Second way**: append the section to `docs/bugs/<existing>.md`. The README line stays.
3. **Card**: run
   `scripts/review_merge_cards.py "<model>, <date>" <pack dir>` (e.g. `"GLM-5.4, 2026-12-06"
   ~/.cache/tinycc-review/glm5b/grp_setif_or_taut__so_fail_19`).
   - It appends the card's sections to `docs/review/cards/<source path>.md` and fills every `- by:` line.
   - Before merging, the `- report:` line of each function with a bug names its slug (`- report: <slug>.md`).
   - A card whose agent ran out (quota, timeout) and wrote only the skeleton is not merged.
4. **Lists**: run `python3 scripts/review_list.py` to regenerate `docs/review/functions/*.md`, then
   `python3 scripts/review_list.py --check`. That check lists stale cards: those of fixed reports, and the other sessions'.
5. **Commit**: stage named paths only, never `git add -A`. For example:
   `git add docs/bugs/<slug>.md docs/bugs/README.md docs/review/cards/<path>.md docs/review/functions`.
   - Leave out what is not yours: `scripts/gen_unity.py`, newlib, `test-logs/`, a file named `-`, other sessions' files.
   - The message says what was found and by whom, e.g. `docs: group review 2026-12-06: 3 new bug reports, cards for
     40 functions`. End it with the Co-Authored-By line.
6. **Sandboxes**: copy the new `docs/bugs` into each sandbox's `bugs/` so the next agents see the new reports.
   `bugdesk_cloud.py add`/`add_items` do this whenever they queue.

The yasos.zig side, i.e. the `libs/tinycc` gitlink bump on yasos `main`, is the combining session's step, after
`deliver/readonly` goes into `mob`.

## Tooling changes

Changes to the bug desk and judge tools are made on `feat/bugdesk` in the worktree `~/repos/tinycc-bugfix-console`,
then merged into `deliver/readonly` in the shared tree: `git merge feat/bugdesk` there. Changes to the shared tree's
own scripts are committed on `deliver/readonly` directly.
