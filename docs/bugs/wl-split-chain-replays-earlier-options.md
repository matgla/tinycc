# Splitting a `-Wl,` argument at the end of a `-Wl,` option chain replays earlier suboptions (`missing --end-group`)

**Status:** open · **Severity:** correctness (valid link rejected; cumulative linker options duplicated) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When a `-Wl,` option contains a comma-separated chain ending with an option whose argument follows in the next `-Wl,` (e.g. `-Wl,--start-group,-soname -Wl,libx.so -Wl,--end-group`), `link_option` sets `*ptr = p` (`*p == 0`) and returns `0`, so `tcc_set_linker` returns `0` and `TCC_OPTION_Wl` preserves `s->linker_arg`. When the next `-Wl,libx.so` arrives, `tcc_set_linker` re-parses `s->linker_arg` from the beginning and re-executes every earlier suboption in the chain: `--start-group` adds a second `AFF_GROUP_START` marker (making the link fail with `missing --end-group`), and `-rpath=` appends a duplicate path entry.

## Reproducer

`out/p10_wl_split_group_link.c`:
```c
// flags: -Wl,--start-group,-soname -Wl,libx.so -Wl,--end-group
#include <stdio.h>

__attribute__((noinline)) int f(int x) { return x + 1; }

int main(void)
{
  printf("%d\n", f(41));
  return 0;
}
```

| compiler / command | result |
|---|---|
| `gcc -Wl,--start-group,-soname -Wl,libx.so -Wl,--end-group p10.c -o t.out` | rc 0 |
| `clang -Wl,--start-group,-soname -Wl,libx.so -Wl,--end-group p10.c -o t.out` | rc 0 |
| `armv8m-tcc -ccompat -nostdlib -nodefaultlibs -Wl,-oformat=elf32-littlearm -Wl,-e,main -Wl,--start-group,-soname -Wl,libx.so -Wl,--end-group p10.c -o t.elf` (with minimal `int main(void){return 0;}`) | rc 1 (`tcc: error: missing --end-group`) |
| `armv8m-tcc` control with `-Wl,--start-group,-soname,libx.so,--end-group` | rc 0 |
| `DIR/judge out/p10_wl_split_group_link.c` | `error` (fails earlier at `-c` on `boot.o` due to `args-parser-group-marker-breaks-compile-only.md`) |

## Root cause

Pass: none (driver `-Wl,` linker option parser).
- `source/driver/libtcc.c:3274-3280` (`link_option`): when `*q == '='` and `*p == 0`, sets `*ptr = p` and returns `0` to request continuation from the next `-Wl,`.
- `source/driver/libtcc.c:3363-3523` (`tcc_set_linker`) and `5208-5217` (`TCC_OPTION_Wl`): `tcc_set_linker` mutates `s` on each earlier suboption in `option` (`args_parser_add_group_marker`, `copy_linker_arg(&s->rpath, ...)`, etc.) before encountering the trailing incomplete suboption where `else if (p) return 0;` leaves `s->linker_arg` populated; the next `-Wl,` concatenates onto `s->linker_arg` and calls `tcc_set_linker(s, s->linker_arg.data)` from the start of `s->linker_arg`, re-executing all earlier suboptions.

Missing condition: `tcc_set_linker` must only save/replay the unconsumed trailing suboption (not already-applied earlier suboptions in the `-Wl,` chain) when waiting for the next `-Wl,` argument.

## Regression lock

none

## Likely fix

Have `tcc_set_linker` update or advance the unconsumed tail (e.g., pass `CString *` or return/advance the offset of the current suboption `option` when `p` awaits continuation so `TCC_OPTION_Wl` keeps only the trailing incomplete option in `s->linker_arg`), instead of re-parsing the entire `s->linker_arg` from index 0.

**Fix complexity:** S
