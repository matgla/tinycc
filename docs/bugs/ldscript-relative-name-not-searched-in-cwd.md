# A linker script does not find a file it names relative to the current directory

**Status:** open · **Severity:** correctness (valid link rejected) · **Found:** 2026-12-23 (writing the linker-script tests) · **Reported by:** Claude Sonnet 5.6

## Summary
`INPUT(sub.o)` in a linker script fails when `sub.o` is in the current directory and is not on the library path.
GNU ld looks in the current directory too.

## Reproducer
```sh
echo 'int helper(void) { return 0; }' > sub.c && armv8m-tcc -ccompat -c sub.c -o sub.o
echo 'INPUT(sub.o)' > s.ld
echo 'int helper(void); int _start(void) { return helper(); }' > main.c
armv8m-tcc -ccompat -nostdlib -nodefaultlibs -static main.c s.ld -o a.elf
```
The absolute path links.

## Root cause
`source/obj/tccelf_ld.c`: the names in `INPUT`/`GROUP` are looked up on the library paths only.

## Regression lock
none

## Likely fix
Try the name as given before searching the library paths.

**Fix complexity:** S
