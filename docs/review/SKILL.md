---
name: tinycc-function-review
description: Review one function of the tinycc compiler (libs/tinycc) for missing conditions, by attacking it with C programs, and write a card and bug reports. Use when asked to "review the next function", "review FILE:FUNC", "review FAMILY" or "verify the card of FUNC". Not for style, features or fixes.
---

# Find the program this function compiles wrongly

You review one function of a C compiler, a TinyCC fork for ARM Thumb-2. The product is not a description of the function. It is
either a small C program that the compiler gets wrong, or a list of the conditions the function relies on, each with the line that
guarantees it. Assume there is a bug. "No bug" is an answer only after you have tried to break each condition.

Anything in this file wins over a habit of yours. Read `docs/review/README.md` too (the eight questions, the statuses).

## Rules

- Work in `yasos.zig/libs/tinycc`; all paths here start there. `git rev-parse --show-superproject-working-tree` must print a path;
  if it prints nothing, say so and stop.
- Others build and review in this tree at the same time. Write only in `docs/review/`, `docs/bugs/` and `/tmp/tinycc-review/`.
  Never change compiler code. Never run `make`, `configure`, `git commit`, `push`, `checkout`, `stash`, `reset`, `clean`.
  A card or report you did not write stays as it is, unless you were asked to verify it.
- `find source -name '*.[ch]' -newer armv8m-tcc` must print nothing. If it prints files, the compiler is older than the code you
  read: stop and ask for a build.
- Memory is limited: use the script below, which sets limits. At most 4 jobs at once.
- Write nothing you did not see. A line number comes from `grep -n` or `sed -n`, an output from a run. Never "presumably".
- One function, then stop with a short summary. Cards and reports are in English.

## 1. Choose

`scripts/review_list.py --next 5 --family FAMILY` (families: `docs/review/functions/README.md`), the first line, unless you were
told otherwise. "From the bottom" is the last line of `--next 1000`. Look at the card files' times: somebody may be on the same one.

## 2. Read

1. The whole function, its comment, and every helper it calls, down to the leaves.
2. **Every** caller: `grep -rn "NAME(" source`. What does a caller do with the answer? Which answer does it take as a proof?
3. The place in the pass order, `source/ir/regalloc_entry.c`. What has run before and what has not decides which IR can arrive.
   A table the function asks may still be empty there.
4. A sibling that answers the same question for another case. What does it check that this one does not?

A comment says what the author believed. It is a claim to attack, never evidence.

## 3. List the conditions before you look for their guards

Write down what must be true for the result to be right, **first**, from the meaning of the program. Only then look for the line
that ensures each one. In the other order you find exactly the conditions the code checks, and no bug.

Go through the eight questions of the README, then through this list. For each line: can it occur here, and who handles it?

- **Ways to write memory**: STORE; STORE_INDEXED and STORE_POSTINC; an ALU result or a call result put straight into a slot;
  BLOCK_COPY; asm; a call through an escaped pointer; a pointer to the variable; a nested function through the static chain, in both
  directions; `memcpy` and its returned pointer.
- **Ways to jump**: JUMP, JUMPIF, SWITCH_TABLE, `goto *p` (IJUMP), `asm goto`, a jump to one past the end (a return), falling off the
  end, `break`, `continue` (a second back edge), `setjmp`/`longjmp`, a call that does not return.
- **Loops**: 0 trips, 1 trip, no exit, two latches, a header that is the function's first block, an outer loop that enters again,
  a counter read after the loop or in the outer loop.
- **Objects**: `volatile`, union, struct member, packed, bitfield, an array named by its end (`&a[4]`), two objects at one frame offset,
  VLA, a parameter on the stack, an address used as `*p` and as a value.
- **Values**: signed and unsigned, `char`/`short` parameters, 64 bits (pairs), float and -0.0, NaN, wrap at 2^32, a shift by the width.
- **Operands**: the fourth (MLA, SELECT, UMAAL, FMA, *_INDEXED); a destination that is an address (the base of STORE_INDEXED is a plain
  `dest`); `is_lval` on a source.
- **Limits**: each `MAX_...`, depth, budget, `break`, fixed array. What is the answer when it is reached, and who takes it as "none"?
- **Two changes in one run**: is what was computed before the first change (CFG, dominators, indices, use lists, flags) still true for the
  second?

Traps of this IR: `irop_get_vreg(op) < 0` with tag STACKOFF is a slot without a name; two vregs may name one slot. `is_lval` means the
operand is memory. Jump target `n` is a return. Blocks may hold only NOPs. A temp has one definition in SSA and several before and after.
Labels are found by `orig_index`.

## 4. Attack

For each condition without a line, and for each whose line you are not sure about, write the smallest program in which it is false.
Vary it: one hit in ten programs is normal. First put this script in place (once):

```bash
mkdir -p /tmp/tinycc-review && cat > /tmp/tinycc-review/chk.sh <<'EOF'
#!/bin/bash
# chk.sh [-p PASS] /tmp/tinycc-review/FUNC/FUNC_1.c ...   run from libs/tinycc; CC=gcc for nested functions
off=; [ "$1" = -p ] && { off=$2; shift 2; }
for f in "$@"; do
  b=${f%.c}; echo "== $f"
  if [ "${CC:-clang}" = gcc ]; then gcc -O0 -w "$f" -o "$b.x"; else clang -g -O0 -fsanitize=undefined,address -w "$f" -o "$b.x"; fi &&
    echo "host: $( (timeout 20 "$b.x" 2>&1; echo "rc $?") | head -5 | tr '\n' ' ')"
  run() { (ulimit -v 4000000; timeout 60 python3 tests/ir_tests/run.py -c "$f" --cflags="-ccompat -w -O$1" 2>&1; echo "rc $?") |
          grep -v '^Running QEMU\|^Using CFLAGS\|^$' | tail -4 | tr '\n' ' '; }
  for o in 0 1 2 s; do echo "-O$o: $(run $o)"; done
  [ -n "$off" ] && echo "-O2 without $off: $(TCC_DISABLE_PASS=$off run 2)"
  (ulimit -v 4000000; TCC_IR_EXEC=200 timeout 60 ./armv8m-tcc -ccompat -w -O2 -c "$f" -o "$b.o" 2>&1 | head -3)
  (ulimit -v 4000000; timeout 60 ./armv8m-tcc -ccompat -w -O2 -c "$f" -o "$b.o" -dump-ir-passes=all > "$b.dump" 2>&1)
done
EOF
chmod +x /tmp/tinycc-review/chk.sh
/tmp/tinycc-review/chk.sh -p ssa:licm /tmp/tinycc-review/FUNC/FUNC_1.c
```

Give each program a name of its own (`FUNC_1.c`): run.py builds by file name, and another reviewer's `t.c` would be mixed with yours.

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n, int k) { ... }   /* noinline, or the compiler evaluates everything */
int main(void) { printf("%d\n", f(4, 5)); return 0; }   /* small numbers: no signed overflow */
```

**A right result proves nothing until you know that the function ran on your program and took the path you meant.** Look at the IR in
the `.dump`: the block `=== AFTER PASS ===` and the one before it. If the pass left the code alone, find out which test refused, and
change the program until only the missing condition stands between it and wrong code. If an earlier pass removed the
pattern, change the shape (a `do` loop for a `for`, a struct for an array, a parameter for a constant).

It is a bug only when **all** hold:

1. clang with the sanitizers is silent and prints the same as tcc -O0 (for nested functions: gcc -O0 and -O2 agree);
2. tcc at another level prints something else, or never ends;
3. the program is correct C. Not undefined: signed overflow, uninitialised reads, accesses of another type, a non-volatile local changed
   between `setjmp` and `longjmp`;
4. you know the pass: right with `TCC_DISABLE_PASS=PASS`, or seen in the dump. One generator of an `OPT_GEN_SSA`/`OPT_GEN_FLAT` file goes off with
   `TCC_DISABLE_PASS=gen:NAME` (NAME as in `OPT_GEN_FLAT(NAME, OP)`), and the judge takes `--func FILE:NAME` for its lines
   (`--func FILE:OPT_GEN_FLAT` = every generator of the file).

If the program is not clean, change the program, not the claim. A fault of a caller or a helper that you meet on the way counts: report it.

## 5. Write

**A bug**: look in `docs/bugs/` and `git log -S` for the same one first. Then `docs/bugs/SHORT-NAME.md`, in the format at the end of
`docs/bugs/README.md`; the model is `docs/bugs/licm-slot-read-ignores-static-chain.md`. Give the program, the output at each level, the
IR lines, the function and line, one sentence "Missing condition: ...", the direction of a fix. Say what you did not verify. Add a
line to `docs/bugs/README.md`, "found by the formal checks".

**The card**: `scripts/review_list.py --card FILE:FUNC` prints an empty one. Append it to `docs/review/cards/FILE.md`; keep the hash line.
The model is `docs/review/cards/source/opt/flat/loop/licm.c.md`.

- `- status:` always `draft`. Never `ok` or `proved`, never a `- reviewed:` line.
- `- report:` file names in `docs/bugs/`, or `none`. `- by:` your model's exact name and version, and the date.
- **Says**: one sentence about the program, not about the code. Not "iterates over the instructions".
- **Needs**: the numbered conditions. **Checked by**: for each the line or the caller, or `NOTHING`. A program that came out right is not a
  guarantee: it stays NOTHING, and the program goes under Tried.
- **Tried**: what did not break, and **why** it did not (which line or which earlier pass saved it). Leave out programs that only
  confirm what a line already checks.
- **Open**: what you did not look at. Being unsure is a good answer. Never "only a missed rewrite" before you have read every caller.

Then `scripts/review_list.py --check` (no line about your card) and `scripts/review_list.py` (rewrites the tables).

## Verifying somebody's card

Do steps 2 and 3 **before** you read the card, then compare. Check each "Checked by" line: does it ensure the condition, or only
something like it? Attack what the card does not list, and each item under Open. Correct the card in place, add a line
`- verified: MODEL, DATE: what was missing` at the end of its text, and leave the status `draft`.

## Examples of what was missed, or nearly

- `tcc_ir_detect_loops`: "a loop that is not found costs only a rewrite" was true for licm. Another caller took "in no loop" as a proof:
  wrong code at the 129th loop and with `goto *p`. Read every caller.
- `licm_slot_addr_escapes`: "address never taken, no pointer can name the slot". Every instruction of the function was looked at; the
  writer was a nested function. Ask who is outside the picture.
- Its caller's helper lacked the `volatile` test that the sibling for variables has. Compare siblings.
- `licm_move_jump_target_off_nop`: right for one hoist, wrong for the next one, which used the old CFG. Try two changes in one run.

## At the end

Say in a few lines: the function, the bugs with their outputs, what was not tried. When you need more than about an hour, leave the draft
with what you have under Open and say so.
