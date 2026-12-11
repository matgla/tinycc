# -fstack-usage / -fcallgraph-info: tcc segfaults when the .su / .ci file cannot be written

**Status:** open · **Severity:** crash (tcc segfault, every level) · **Found:** 2026-12-10 (Sonnet review of `su_callees`, stack_usage.c group) · **Reported by:** Sonnet 5.5 (Claude Code) (program, judge crash seen), claude-opus-5-5 (verification, cause)

## Summary
`su_open` (source/backend/generators/stack_usage.c:446-456) reports a failed `fopen` with `tcc_error_noabort`. Both
callers of `tcc_stack_usage_write` run it after the compile has left the compile state (`tcc_exit_state` set
`tcc_state = NULL`), so `error1` (source/driver/libtcc.c:1832) dereferences a NULL `s1` (`s1->diag_any_header`, line
1837) and tcc dies with SIGSEGV instead of printing "could not write '...'".

This is why every `// flags: -fstack-usage` or `-fcallgraph-info` program of the review judge ends as `error`: the
judge links in one step with the tree as the (read-only, bwrap) working directory, and tcc writes `<source
basename>.su` into the working directory there (libtcc.c:3057-3063).

## Reproducer
`out/h0.c`:
```c
// flags: -fstack-usage
#include <stdio.h>
int main(void){ printf("hi\n"); return 0; }
```
```
TCC="armv8m-tcc -ccompat -nostdlib -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -w -O0 -fstack-usage -Iinclude -isystem/usr/arm-none-eabi/include"
mkdir q.su;  $TCC -c h0.c -o q.o                             -> SIGSEGV (rc 139)   (.su beside the object)
mkdir h0.su; $TCC h0.c -o z.elf -Wl,-oformat=elf32-littlearm -> SIGSEGV (rc 139)   (link mode: <basename>.su in the cwd)
```
| run | result |
|---|---|
| writable cwd, compile+link or -c | the .su written, rc 0 |
| judge (`./judge out/h0.c`, read-only cwd), or the .su path is a directory | tcc SIGSEGV |

gdb (judge sandbox, link step): `error1` <- `_tcc_error_noabort` <- `su_open` <- `tcc_stack_usage_write` <-
`tcc_add_file_internal` <- `main`. The `-c` path crashes the same way from source/driver/tcc.c:726.

## Root cause
Pass: none (driver / output of the stack-usage generator).
- source/backend/generators/stack_usage.c:452-454: `fopen` failure -> `tcc_error_noabort(...)`.
- source/driver/libtcc.c:3063 (after `tcc_compile` returned) and source/driver/tcc.c:726 (after `tcc_output_file`) call
  `tcc_stack_usage_write` with `tcc_state == NULL`.
- source/driver/libtcc.c:1835-1837: `error1` takes `s1 = tcc_state` and uses it unchecked.
Missing condition: a diagnostic outside the compile state needs the state entered (`tcc_enter_state(s1)` around the
write) or `error1` must not be reached with `tcc_state == NULL`.

## Regression lock
none

## Likely fix
Wrap the body of `tcc_stack_usage_write` in `tcc_enter_state(s1)` / `tcc_exit_state(s1)` (or have `su_open` take the
state and report through a path that does not need `tcc_state`), and make the failed write count as an error so the
compile returns non-zero. Consider writing the link-mode `.su` beside the output instead of the cwd.

**Fix complexity:** S
