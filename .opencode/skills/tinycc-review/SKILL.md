---
name: tinycc-review
description: Review functions of the tinycc compiler (optimizer passes, IR, register allocator, Thumb-2 backend, yasc lifetime checks) for missing conditions, one function card at a time, or work through the queue of open reports of the IR interpreter. Use when asked to "review tinycc", "review the next function", "make a review card", "work the review queue", "triage an ir_check report", or to look for wrong-code conditions in a pass. Not for adding features or for style review.
---

# Reviewing tinycc, one function at a time

You review functions of a C compiler (a TinyCC fork for ARM Thumb-2) for missing conditions. You work in this tree only.
Do not push. Do not touch any other directory.

## Pick the mode

- **cards** (default): "review the next function", "review FAMILY", "review FILE:FUNC". Follow *One function at a time*.
- **queue**: "work the queue", "triage". Follow *The queue*. Often quicker: the program is already there.

In both modes finish one item completely, say in two lines what came out, then stop, or take the next one when you were asked for several.

## Once, at the start

Work in the tinycc tree inside yasos.zig (`libs/tinycc`): the cards and reports live there and nowhere else.
`git rev-parse --show-superproject-working-tree` prints a path there. When it prints nothing, you are in some other copy: say
"start me in yasos.zig/libs/tinycc" and stop.

Others build and commit in this tree. So:

- write only in `docs/review/`, `docs/bugs/` and `/tmp/tinycc-review/`; leave changes you did not make alone;
- do not run `configure`, `make` or `git submodule`; use the `./armv8m-tcc` that is there;
- `find source -name '*.[ch]' -newer armv8m-tcc` must print nothing. When it prints files, the compiler is older than the code
  you read: ask the user for a build before you run a counterexample.

```
mkdir -p /tmp/tinycc-review
python3 tests/ir_tests/run.py -c /tmp/tinycc-review/t.c --cflags="-ccompat -O1"   # compile and run a program on QEMU
```

Read `docs/review/README.md` (the eight questions) and `docs/ir_checks.md`.

## One function at a time

1. `scripts/review_list.py --next 5 --family FAMILY` and take the first one, unless you were given one.
   Nothing listed: add `--max-lines 5000` (README.md, "Functions too long"), then go to the next family.
2. Read the **whole** function, its comment, every static helper it calls, and two or three callers. Find the callers with
   `grep -rn "FUNCTION(" source`, not by the type it returns: other code may build the same struct itself, and then it is no
   evidence for this card.
3. `scripts/review_list.py --card FILE:FUNC` prints a card. Append it to `docs/review/cards/FILE.md`. Keep the hash line.
4. Fill it in:
   - **Says**: one sentence, about the program, not about the code ("a load of slot S gives the value last stored
     there"), never "iterates over the instructions".
   - **Needs**: number the conditions. Go through the eight questions of README.md; write "n/a" with a reason.
     For a `fact`, test the empty answer too: which caller takes "nothing found" or 0 as a proof? Then "everything is found"
     is a condition. Each limit (`MAX_...`, a `break`, a depth or budget) and each opcode the function does not look at
     (IJUMP, SWITCH_TABLE, `asm goto`) is a candidate for a counterexample. Do not write "only a missed rewrite" before you
     have read every caller.
   - **Checked by**: for each condition a line number, or the caller that ensures it. If you cannot point at a line,
     write NOTHING. Do not write "presumably".
   - Now, for each NOTHING, write the smallest C program in which the condition is false, and run it as below.
   - It printed something wrong: write a report (*A bug*, below) and put its file name in `- report:`. The program and its
     output go in the report, **not** in the card.
   - **Tried**: for each NOTHING that did not break: one line, what you ran. Leave the section out when there is none.
   - **Open**: what you did not look at, or are unsure about. Unsure is a good answer.
5. `- status:` is always `draft`, with or without a bug. `- report:` is `none` or file names of `docs/bugs/`. `- by:` is your
   model's name and the date. Never write `ok` or `proved`, and never write a `- reviewed:` line. A `STALE` card: read the
   new code, correct the card in place, take the new hash from `--card`, and drop the closed report from `- report:`.
6. `scripts/review_list.py --check`: no line about your card. Then `scripts/review_list.py`, which rewrites the tables.

## The queue

`docs/plans/queue_gcc_dg.md` is a table of programs where a check saw a difference and nobody has said why.

1. Take the first line with state `open` (or the one you were given). Reproduce it: compile that file
   with `TCC_IR_EXEC=200 TCC_IR_VERIFY=1 ./armv8m-tcc -ccompat -w -O2 -c FILE -o /tmp/tinycc-review/x.o` (never /dev/null).
2. Add `-dump-ir-passes=all` and compare the IR before and after the pass the report names. Work out what it relied on.
3. Reduce it to a program of a few lines with a `main` that prints a result, and run it as below.
4. Replace `open` by one of these. Never delete a line.
   - `bug: REPORT-NAME`: a wrong program on QEMU, and you wrote the report (*A bug*, below);
   - `undefined: ...`: the source program is undefined in C; name the rule;
   - `tool: ...`: the check models something wrongly; say what. Do not change the check;
   - `unsure: ...`: what you know so far. The next reader starts from it.

## Running a counterexample

Every compiler run and every program gets a memory and a time limit: some inputs make tcc take all memory. Begin a shell
command that runs tcc with `ulimit -v 4000000;` and put `timeout 60` before each program. Programs built with the
sanitizers do not start under `ulimit -v`: run them in a command of their own, with `timeout 20`. Never more than 4 jobs.
Your programs go to `/tmp/tinycc-review/`.

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x) { ... }   /* noinline, or the compiler evaluates everything */
int main(void) { printf("%d\n", f(3)); return 0; }
```

```
for o in 0 1 2 s; do python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O$o"; done
TCC_IR_EXEC=200 ./armv8m-tcc -ccompat -O2 -c t.c -o /tmp/tinycc-review/x.o     # names the guilty pass, if any
./armv8m-tcc -ccompat -O2 -c t.c -o /tmp/tinycc-review/x.o -dump-ir-passes=all # the IR after every pass
gcc -O0 -fsanitize=undefined,address -w t.c && ./a.out            # the program itself must be clean
```

It is a bug only when **all** hold: gcc with sanitizers says the program is clean and prints the same as tcc -O0; tcc at
another level prints something else. If the program is not clean, change the program, not the claim. Use a time limit:
a wrong loop may never end.

## A bug

1. Look in `docs/bugs/` and `git log -S` for the same one.
2. Write `docs/bugs/SHORT-NAME.md`: the program, the output at each level, the pass, the function and line, the condition
   that is missing, the direction of a fix. The files of the same kind there are the model.
3. Put its file name in the card's `- report:` line, and a line in `docs/bugs/README.md`, "found by the formal checks".
4. Only when you were asked to fix, and then in a worktree (docs/review/PROMPT.md, "A fix"), not in this tree: first a test in `tests/ir_tests` that fails; then the smallest fix at the place that
   lacks the condition. Never switch the pass off, never special-case the test. Then `make cross`, the test,
   `scripts/ir_check.py -O 1,2,s -n 30 tests/ir_tests`, the test suite (`make test -j4`), delete the report,
   one commit. If the fix grows past about 30 lines, stop and leave the report.

## Stop and say so when

- you need more than about an hour for one function: leave what you have as `draft` with `unsure`;
- a tool crashes or disagrees with QEMU: that is a finding about the tool, write it under **Open**;
- you have done 20 cards: stop for the review.

## Known traps

- `irop_get_vreg(op) < 0` with tag STACKOFF is a frame slot without a name; two vregs may name one slot.
- `is_lval` means the operand is memory. A destination with it, or a STACKOFF destination, is a write to memory, whatever
  the opcode.
- Jump target `n` (one past the last instruction) is a return.
- A block may hold nothing but NOPs. SSA may keep edges that a folded jump no longer has.
- A temp has one definition in SSA form and several before and after it.
- Reading an uninitialised variable, signed overflow, and accesses of different types (except `char`) are undefined in
  C: a pass may use them.
