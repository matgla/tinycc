# An ld script that names another ld script (INPUT/GROUP, e.g. `-lm` with glibc's libm.so) fails with "unexpected end of file"

**Status:** open · **Severity:** correctness (valid link rejected) · **Found:** 2026-12-11 (Sonnet review of `ld_add_file_list`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The ld-script reader keeps its state (`s1->fd`, the pushed-back character `s1->cc`) in TCCState. When an INPUT/GROUP
list names a file that is itself a script, `ld_add_file` -> `tcc_add_file_internal` -> `tcc_load_ldscript` overwrites
`s1->fd`/`s1->cc` with the inner script's and never restores them; the inner fd is closed after loading. The outer
`ld_add_file_list` then reads from the closed descriptor, gets EOF, and fails with "unexpected end of file". GNU ld
links the same scripts.

## Reproducer
`out/p8.c` (judged with x86_64-tcc on the host: tccelf_ld.c's DSO/script path is exercised there; the reader code is
shared by every target):
```c
#include <stdio.h>
#include <math.h>
#ifdef __TINYC__
#pragma comment(option, ".../out/s8.ld")
#endif
__attribute__((noinline)) double f(double x){ return sqrt(x); }
int main(void){ printf("%d\n", (int)f(16.0)); return 0; }
```
`out/s8.ld`: `INPUT ( .../out/empty.ld )`; `out/empty.ld`: `/* nothing */`.

| build | output |
|---|---|
| hosts (clang, gcc) | `4` |
| gcc p8.c s8.ld -lm (GNU ld takes the script) | `4` |
| tcc -O0 (judge: `error`), every level | `tcc: error: unexpected end of file` / `s8.ld: unrecognized file type` |

Same failure: `out/p1.c`-`p7.c` (`GROUP ( -lm )` etc.: glibc's libm.so is itself a script; `INPUT ( inner.ld empty.ld )`).
Controls: `out/p9.c` (`INPUT ( )`) and `out/p10.c` (`INPUT ( /lib64/libm.so.6 )`, a real DSO) link and print 4.

## Root cause
Pass: none (link step). source/obj/tccelf_ld.c: `tcc_load_ldscript` sets `s1->fd = fd; s1->cc = -1;` (lines 574-575)
and returns without restoring them; `ld_inp` (line 312-323) reads `s1->fd` / `s1->cc`. The nested load is
`ld_add_file_list` line 522 (`ld_add_file`), and source/driver/libtcc.c:3049 closes the inner fd after
`tcc_load_ldscript` returns. The EOF the outer list then sees gives the error at tccelf_ld.c:480.
Missing condition: the reader state of a script being parsed must survive a nested `ld_add_file` that loads another
script.

## Regression lock
none

## Likely fix
In `tcc_load_ldscript` save the old `s1->fd` and `s1->cc` at entry and restore them before every return (or make the
reader state a local struct passed to `ld_next`/`ld_inp`).

**Fix complexity:** S
