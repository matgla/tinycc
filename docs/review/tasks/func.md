# Review one function of a C compiler for correctness

DIR = {DIR}. Everything you need to start is in DIR/code.md: the function with line numbers, its helpers in the same
file, what it calls in other files, the meaning of every IR op it names, the bug classes it is exposed to (with the
lines that name a guard), the open reports about its file, and its callers. Read the tree only for what code.md lacks;
do not re-read what code.md shows. Do not read the cards under docs/review/cards for this function's file.

How:
1. From the meaning of a program write down everything that must be true for the function to be right, before you look
   for guards. Start from the bug classes in code.md: each is a condition that failed elsewhere.
2. Find the line that ensures each condition. Does it ensure the condition itself, or only something like it? A comment
   is a claim, not evidence.
3. For each condition without a line, or with a doubtful one, judge the smallest program in which it is false. "missed":
   find out why, change the program. Vary it: one hit in ten is normal. Put programs in batches of several files.
4. A "same" never proves a condition. It is "attacked, not guarded".

For a function of more than 800 lines choose the parts that decide facts or rewrite, and say in Open which line ranges
you did not review.

Result:
- card.md: fill in the skeleton (keep its hash line). status: draft. by: {BY}, {DATE}. Says, Needs (numbered), Checked
  by (a line number each, or NOTHING), Tried (one line each), Open. The `- report:` line takes only bare file names,
  comma separated, or `none`.
- NAME.md for each new bug (below).
- Final message, at most 15 lines: new bugs with their programs' paths, known bugs met, conditions with NOTHING, open.
  For a card, an honest "weak: the code hardly ran" is worth more than a long list of "same".

## Tools and rules

The tree is ~/repos/yasos.zig/libs/tinycc (a TinyCC fork for ARM Thumb-2). Write only in DIR. Change nothing in the tree:
no make, configure, git command that writes, no process killing; do not spawn agents.

- DIR/judge FILE.c ...  Verdicts: "hit" = valid program, the hosts (clang with ASan and UBSan, clang -O2, gcc -O2) and
  tcc -O0 agree, another level of tcc differs: a real miscompile. "same" = no difference, with the lines of each
  function in DIR that ran. "missed" = no function reached a quarter of its lines: it proves nothing. "unclean",
  "rejected" = invalid program. "o0" = tcc -O0 itself differs from the agreeing hosts: wrong code too (front end, ABI, codegen); report it like a hit unless it is a known bug.
- {DUMP} FILE.c [1|2|s]  the IR after every pass, long: redirect to DIR/out and filter.
- TCC_DISABLE_PASS=NAME in the environment of both switches a pass off (gen:NAME for one OPT_GEN generator).

Programs go to DIR/out: complete files with printf, standard headers only, one call per printf argument list; attacked
code in __attribute__((noinline)) functions with their inputs as parameters; no undefined behaviour; no dependence on
the size of long or of pointers. Plain `char` is unsigned on ARM and signed on the hosts: write `signed char` or
`unsigned char`. A sanitizer under the judge: #ifdef __TINYC__ / #pragma comment(option, "-fsanitize=undefined") / #endif.
The judge builds with -fno-pic -mno-sb-relative-got: pass the same flags to armv8m-tcc when you look at code.
Modes of the judge (2026-12-08, options 2026-12-10):
- x86_64: a function of source/backend/arch/x86_64/, or one only x86_64-tcc runs, is judged with x86_64-tcc on the host
  (same verdicts; long and pointers are 8 bytes there).
- Stated output: yasc code (module.c: `module`, `export`) has no host compiler: a program with `#pragma yasc` states its
  output, one `// expect: LINE` comment per output line (and `// expect-rc: N`), which stands in for the hosts; a module
  unit makes main private, so export it (`export public { int main(void); }`). A C program no host builds (ARM inline
  asm, a GNU nested function) states its output the same way; a program the hosts build is judged by them.
- Diagnostics: the IR checks (lifetime, array bounds, taint: source/ir/lifetime.c, bounds.c, taint.c) only run under
  -W flags, and their bugs are a wrong or a missing warning. A program with `// diag: FLAGS` (e.g. `// diag:
  -Warray-bounds=2`, `// diag: -Wlifetime` with `#pragma yasc`) is compiled (-c, no -w) at -O0 and each level; a line
  that must get a diagnostic ends with `// expect-warning: TEXT` or `// expect-error: TEXT` (TEXT: part of the
  message), and every other warning or error on the program's lines is a mismatch. -O0 against the comments is `o0`,
  a level against -O0 `hit`. A false warning: a correct program with no expect comment on that line.
- Program options (2026-12-10), one comment line each, in any mode above:
  - `// flags: F...`: more tcc flags for every build: -g, -fsanitize=undefined, -fsanitize=bounds,
    -fstack-protector-strong, -f[no-]X, -D/-U (not -b: its runtime is not built for ARMv8-M; not -fstack-usage or
    -fcallgraph-info: the sandbox cannot take their file, use `// diag: -Wstack-usage=N`). The hosts
    build without them, so a correct program prints the same; a check that traps a correct program is a bug. Use this,
    not `#pragma comment(option, "-g")`, which crashes tcc (docs/bugs/pragma-option-g-crashes-in-tcc-debug-end.md).
  - `// float-abi: hard`: built and linked for AAPCS-VFP (-mfloat-abi=hard -mfpu=fpv5-sp-d16, hard-float newlib):
    the VFP argument passing, VFP returns and the vfp encoders (thop_vfp.c) run only so.
  - `// judge: format`: tcc -format mode (source/driver/tcc_format.c). The program (C or yasc) is laid out, then laid
    out again, and the original and the laid-out file are built and run at -O0. `hit`: tcc -format's own token check
    fails, the second run changes the text, or the laid-out program builds or prints differently; `rejected`: a file
    it refuses by design (an unterminated comment, a line splice outside a directive). `// format-style: Key: value`
    lines become its .tcc-format (BraceStyle, ColumnLimit, ...: docs/tcc_format.md).
  - `// judge: tir`: the IR-file round trip (source/ir/tir.c). Every function is saved as an IR file (TCC_IR_SAVE) at
    -O0 and each level and compiled back. `hit`: the loader refuses what the writer wrote; `tirdiff`: the code
    differs, the detail has the diff (a field dropped on the way is a bug; a callee's body or a static's value the
    file cannot know is not).
  The line counts cover -O0 too.
The runtime's assembly (lib/*.S) gets line counts too. A path behind an option: #pragma comment(option, "-minline-atomics").

The judge is shared by many agents: call it in the foreground with a Bash timeout of 600000 ms and at most 4 files. Judge
again before you believe a verdict that came from a timeout. At most 40 programs, through DIR/judge only. Do not print
long dumps.

A new bug gets NAME.md in DIR (short slug): the format at the end of docs/bugs/README.md, with program, output at each
level, pass, function and line, one sentence "Missing condition: ...", likely fix, and a line
"**Fix complexity:** S | M | L" (S one missing test in one function, M several places, L a design change);
Open reports are there to show what has failed, not as targets: do not spend programs reproducing one. A function whose
only bug is an open report gets that report on its `- report:` line and you move on; look for a different missing
condition, or the same one on a path the report does not cover (that is new).

**Reported by:** {BY}. Only with a program judged "hit" or "o0". A hit (or o0) whose fault is in another function is still a new bug if
no open report has it. Leave programs that stop the compiler with an internal error in DIR/out too.
USER 2026-12-10: a valid program tcc refuses (judge verdict `error`: a compile or link error the hosts do not give, or
GNU as/ld accept for asm and link input) and a compiler crash or hang are bugs too: report them like a hit, with the
hosts' output as the control. A refusal by design (a documented yasc rule, a GNU extension tcc does not claim) is not.

Write files with the Write tool, then check them on disk with cat: an earlier agent reported a file it never wrote.
