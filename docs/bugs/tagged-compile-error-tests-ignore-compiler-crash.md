# A tagged compile-error test passes when the compiler crashes after the expected diagnostic

**Status:** closed (fixed 2026-12-23: `_run_tagged_qemu_test` rejects sanitizer reports, crash strings, signals, and signal exit codes `>= 128` on failed compiles) · **Severity:** test harness (crashes and memory errors on error paths go unnoticed; no wrong code by
itself) · **Found:** 2026-12-04 (review of bench batch q7, struct_nest) · **Reported by:** claude-opus-5-5

## Summary

`_run_tagged_qemu_test` (`tests/ir_tests/test_qemu.py`) checks that each expected `file.c:LINE: ...` line occurs in the
compiler output. If the compile failed, it returns there (`if not result.success: return`). It never looks at how the
compiler ended. `CompileResult` (`tests/ir_tests/qemu_run.py`) does not even keep the exit status. So the test passes
when the compiler prints the expected error and then dies of SIGSEGV, aborts, or prints an ASan / LSan report (exit 1
from LSan, or the ASan SEGV report). This also defeats the ASan suite run (bench `asan.py`): a memory error on an error
path is invisible to every tagged test.

Example: the q7 struct_nest change crashed in its error cleanup on

```c
enum __attribute__((packed)) E { X = 1/0 };
```

(`s.c:1: error: division by zero in constant`, then SIGSEGV, rc 139). A tagged test whose `.expect` holds that one
line passes on the crashing compiler. Only a later diagnostic, which the crashed compiler never prints, makes it fail.

## Likely fix

Keep the compiler's exit status in `CompileResult`, for example `returncode` from the make / compile step, with the
compiler's own status when make reports it. In `_run_tagged_qemu_test`, on a failed compile, require the status of a
diagnosed error: tcc's 1, not a signal (negative / 128+N) and not ASan's report. Also fail when the output contains
`AddressSanitizer` / `LeakSanitizer` / `Segmentation fault`. Then check every tagged file at all levels: an existing
test may already pass on a crash.

## Regression lock

None yet. Bench agents work around it with a sentinel second error (bench `TESTS.md`).

**Fix complexity:** S (estimate by claude-opus-5-5)
