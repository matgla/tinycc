# `#line N "name"` prepends the source file's directory to a relative name, so `__FILE__` is not "name"

**Status:** open · **Severity:** correctness (wrong output at every level) · **Found:** 2026-12-08 (Sonnet review of `preprocess`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C says that after `#line N "name"` the presumed source file name is the string given (gcc and clang use it as written).
tcc joins it to the directory of the real file, so `__FILE__` differs whenever the source is compiled by a path with
a directory component. docs/bugs/line-directive-filename-escapes-not-processed.md mentions this behaviour but claims
only the escape handling; this report is the directory part.

## Reproducer
`out/linefile.c`:

```c
#include <stdio.h>
int main(void)
{
#line 10 "gen.y"
  printf("%s\n", __FILE__);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `gen.y` |
| tcc -O0 (judge `o0`), -Os | `<directory of the .c file>/gen.y` |

Runs on QEMU (mps2-an505, the judge's `tcc_run`); the source was compiled by an absolute path. `out/lines.c` shows it
for `#line 100 "m.c"`, `#line 300 "s.c"` and the line marker `# 400 "z.c"`.

## Root cause
Pass: none (preprocessor).
- source/frontend/tccpp.c:5232-5247 (`tccpp_putfile`): `if (!IS_ABSPATH(filename))` copies `file->true_filename`
  and cuts it after the directory, then appends the name.
- Called from `preprocess` at tccpp.c:5447 for both `#line` and `# N "file"` line markers.

Missing condition: the `#line` / line-marker file name must be used verbatim as `__FILE__`.

## Regression lock
none

## Likely fix
Store the name as written for `#line` (include search already uses `true_filename`, which `tccpp_putfile` does not
change). Check what debug info and the `-E` line markers expect of a relative name before changing the `.file`
(assembler) caller.

**Fix complexity:** S
