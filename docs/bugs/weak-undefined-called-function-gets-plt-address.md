# Called weak undefined function gets a PLT address instead of 0

**Status:** open · **Severity:** correctness (wrong code, crash) · **Found:** 2026-12-08 (Sonnet review of `elf_output_file`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** M

## Summary

In an ELF executable linked without `-static` and with no shared library that defines it, a weak undefined function
that is also called gets a PLT entry. `hook != 0` is then true, and the call goes through an unbound PLT slot and
faults. Address relocations processed before the first call still give 0, so one function has two addresses.

## Reproducer

`out/weakfn.c`:

```c
#include <stdio.h>
__attribute__((weak)) extern void hook(void);
int main(void) {
  printf("start\n");
  printf("%d\n", hook != 0);
  if (hook)
    hook();
  printf("end\n");
  return 0;
}
```

| build | result |
|---|---|
| hosts | `start 0 end`, rc 0 |
| tcc -O0 (judge, o0) | `start 1`, then fault (rc 1) |
| tcc -O1, -O2 | `start 1`, then fault (rc 250) |
| tcc -O0, -O1 with `#pragma comment(option, "-static")` | `start 0 end` |

`out/probe.c` (every level, judged o0) shows the two addresses: a static `void (*volatile fp)(void) = hook;` and
`hook` read in `main`, which also calls it, print `0 80001030` (hosts `0 0`; 0x80001030 is inside `.plt`,
0x80001010..0x80001050). `out/common.c` (`missing ? missing() : -1` on a weak undefined `missing`) faults the same way
at -O0/-O1/-O2 after its first four lines (hosts print `-1` last).

## Root cause

Pass: none (link step). Traced from the code, not in a debugger; the `-static` run confirms the dynamic path is the trigger. `elf_output_file` (source/obj/tccelf_output.c:1389) takes the dynamic path for every link
without `-static`, even with no DLL loaded. `bind_exe_dynsyms` accepts the weak undefined symbol and leaves it
undefined. `build_got_entries` (source/obj/tccelf_reloc.c:485) then sends its R_ARM_THM_JUMP24 to `jmp_slot`:
`put_got_entry` adds the symbol to `.dynsym` and points the relocation at `hook@plt`, which is defined, so the
weak-reference handling in arm-link.c no longer applies. Later AUTO_GOTPLT_ENTRY relocations (the R_ARM_ABS32 literal)
see `dyn_index` set and are redirected to the PLT as well.

Missing condition: a weak undefined symbol that no loaded shared library defines gets no PLT entry in an executable.

## Regression lock

None.

## Likely fix

In `build_got_entries`, for an ELF executable, skip a weak SHN_UNDEF symbol that has no definition in
`dynsymtab_section`, for both call and address relocations, so that the call is handled as a weak reference and the
address is 0. Check what the YAFF loader and real ELF dynamic linking need before applying it to them.

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gc_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a statically laid out bare-metal executable (the judge's QEMU link), `wk ? wk() : 100` with `wk` weak and defined
nowhere takes the call and faults. The address of `wk` reads as non-zero. This is not caused by --gc-sections: the same
failure happens when `-Wl,--gc-sections` is removed from the link command.

## Reproducer
`out/wk.c` (judged "o0": hosts print `100`, tcc -O0 exits 1 with no output):

```c
#include <stdio.h>
extern int wk(void) __attribute__((weak));
__attribute__((noinline)) int run(void) { return wk ? wk() : 100; }
int main(void) {
  int a = run();
  printf("%d\n", a);
  return 0;
}
```

| build | result |
|---|---|
| hosts | `100` |
| tcc -O0, -O1, -O2, -Os (--gc-sections, the judge's link) | HardFault, exit 1, no output |
| tcc -O0 without --gc-sections | `.plt` and `.rel.plt` are still made (readelf) |

`out/wk4.c` (address and call) and `out/alias.c` (the same `wk ? wk() : 100` beside aliases) are judged o0 too.

Controls (run under QEMU, not judged):
- `out/wk2.c` takes the address only, with no call: prints `0` (correct).
- `out/wk4.c` takes the address and also calls: `p != 0` prints `1`, then faults.
- `out/wk3.c`, weak undefined *object*: correct.

The object code is right (`out/wk.o`: literal with R_ARM_ABS32 wk, `bl` with a branch relocation on wk), so the fault is
introduced by the link.

## Root cause
Pass: none (linker). `source/obj/tccelf_reloc.c: build_got_entries` (line 484 onwards). readelf of the linked
`wk.elf` shows `.rel.plt` with `R_ARM_JUMP_SLOT wk` and a `.plt` section, so the PLT redirection is shown; the
path through the code below is read, not traced.
An SHN_UNDEF symbol with a dynsym index and type STT_FUNC goes to `jmp_slot`, gets a PLT entry, and its relocation is
rewritten to `attr->plt_sym` (end of the loop). Nothing excludes a weak symbol that no loaded library provides, so the
address test sees the PLT stub, and the stub has no target.

Missing condition: an undefined weak symbol that nothing provides must keep value 0 and get no PLT entry.

## Regression lock
none

## Likely fix
In `build_got_entries`, skip PLT/GOT redirection for an STB_WEAK SHN_UNDEF symbol that no loaded library defines (a
weak import that a library does provide must still go through the PLT). The branch relocations in `arm-link.c` already
handle weak undefined symbols.

**Fix complexity:** S
