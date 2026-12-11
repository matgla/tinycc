# Linking folds .text.<fn> sections at 4-byte alignment, so a function's aligned(N) is lost

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `coalesce_split_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__attribute__((aligned(N)))` on a function, N > 4, is not honoured in a linked image when the function is in its own
input section (`-ffunction-sections`, or `section(".text.x")`). The object is right; the link step places the section
at a multiple of 4 only. This is not specific to an optimization level: the code is in the linker.

## Reproducer
`out/falign.c` (`-ffunction-sections --gc-sections`, the judge's build):

```c
NS __attribute__((noinline, aligned(64))) int a(int x) { return x + 1; }
__attribute__((noinline)) int pad(int x) { return x * 3; }
NS __attribute__((noinline, aligned(64))) int b(int x) { return x + 2; }
__attribute__((noinline)) unsigned low(int (*f)(int)) { return (unsigned)((uintptr_t)f & 62); }
/* main prints low(a), low(b), a(1)+b(2)+pad(3); NS is no_sanitize("function") under clang */
```

| build | output (low bits of a, of b, sum) |
|---|---|
| hosts | `0` `0` `15` |
| tcc -O0 | `32` `48` `15` (judge verdict: o0) |
| tcc -O1, -O2, -Os | `32` `44` `15` |

`out/asmalign.c`, explicit `section(".text.hot.k")` with `aligned(32)`: hosts `0 13`, tcc -O0, -O1, -O2, -Os `8 13` (o0).

`falign.o` built with `-ffunction-sections` has `.text.a` and `.text.b` with sh_addralign 64. Built without the flag,
`a` is at 0x0 and `b` at 0x40 of `.text`.

## Root cause
Pass: none (linker). `source/obj/tccelf_output.c:coalesce_split_sections`, line 956:

    align = strncmp(s->name, ".text..", 7) ? 4 : (align > 4 ? align : 4);

Every name other than the loader's `.text..<n>` gets 4, whatever `s->sh_addralign` says. Line 959 does the same to the
first section of the `--hot-text` block (8; read from the code, not run).

Missing condition: a folded section's offset in `.text` is a multiple of that section's own sh_addralign.

## Regression lock
none

## Likely fix
Use `max(sh_addralign, 4)` for every text input. That alone would grow images: in `falign.o` `.text.pad`, `.text.low`
and `.text.main` also carry sh_addralign 64 although only `a` and `b` ask for it. So also give each per-function
section only its own function's alignment where the compiler creates or writes them
(`source/frontend/gen/inline/emit.c:function_text_section` and the deferred split at object output). Line 901's size
estimate already adds sh_addralign per input.

**Fix complexity:** M
