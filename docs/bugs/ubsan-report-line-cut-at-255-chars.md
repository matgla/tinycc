# UBSan runtime report line is cut at 255 characters: long source paths lose the end of the message

**Status:** open · **Severity:** correctness (runtime library: wrong diagnostic text) · **Found:** 2026-12-10 (bench batch q11: every fix failed `test_sanitize.py::test_handler_recover_reports_and_goes_on` under a long tree path) · **Reported by:** Claude Opus 5.5

## Summary

`lib/ubsan.c` builds each report (`FILE:LINE: runtime error: MESSAGE`) in `struct ubsan_out { char buf[256]; }`, and
`ub_str` silently stops at `sizeof o->buf - 1`. The source path comes from the compile command, so a program compiled
from a deep directory gets its message cut. The handler's text then depends on where the tree lives.

## Reproducer

`tests/ir_tests/test_sanitize.py::test_handler_recover_reports_and_goes_on` from a tree whose absolute path is about
85 characters long (e.g. `/shared/linux_data/bench-work/tinycc-agent/<task>/runs/q11/grade/asan-tree`): case `neg`
prints `...: runtime error: negation of -2147483648 cannot be represented in type 'int'; cast to an unsigned type to
negate this value to it` (the trailing `self` is lost) and the test's `re.fullmatch` fails at -O0 and -O2. The same
test passes from a shorter path.

## Root cause

lib/ubsan.c: `struct ubsan_out` (fixed 256-byte buffer) and `ub_str` (truncates without a mark). gcc/clang's runtime
prints the whole line.

## Likely fix

Write the report straight to the output in pieces (path, line, message) instead of assembling it in a fixed buffer, or
flush the buffer when it fills. A regression test compiles `sanitize_cases.c` from a directory with a 200-character
path.

**Fix complexity:** S
