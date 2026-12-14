# Check one condition across many functions of a C compiler

DIR = {DIR}. DIR/candidates.md states one condition that failed in many past reports, gives programs that hit it,
lists its open reports, and then the candidate functions: those whose code does the kind of thing the condition is
about. For each, its trigger lines, the lines that name a guard (if any), and, when the chunk is small enough, its
body. The task is not a full review: answer one question per function.

  Can the condition be broken for this function, and does a line make sure it cannot?

How, for each candidate:
1. Decide whether the condition applies at all: does the function's result change when the condition fails? If not:
   `n/a` with the reason in one line.
2. Find the line that makes it safe: in the function, in its caller, or at the pass's entry (a pass that gives up for
   any function with a computed goto is guarded by that test). A guard that tests something nearby but not the
   condition itself (a flag of another kind, one entry of two) is not a guard.
3. Without a convincing line: adapt one of the example programs to reach this function, and judge it. "missed": change
   the program until the function runs; the judge prints the lines run per function.

Group programs: one program can attack several candidates of the same pass. Spend programs on unguarded candidates
first; a "guarded" verdict needs only the line.

Result:
- findings.md: one section per candidate (the skeleton is there), verdict one of `guarded` (line: file:N),
  `n/a` (reason), `hit` (program, report), `attacked` (programs judged "same", and the lines that ran), `open` (why).
- NAME.md for each new bug (below). Several candidates with one cause make one report.
- Final message, at most 15 lines: new bugs with programs, known bugs met, the unguarded functions that stayed open.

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
