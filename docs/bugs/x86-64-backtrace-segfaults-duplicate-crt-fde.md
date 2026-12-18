# x86_64: `backtrace()` segfaults because `x86_64_fdes` emits duplicate `rbp`-frame FDEs for `crt1.o`/`crti.o` and `tcc_eh_frame_hdr` indexes them

**Status:** open · **Severity:** correctness (crash) · **Found:** 2026-12-16 (review of `tcc_eh_frame_start` / `tcc_eh_frame_hdr`) · **Reported by:** Antigravity, 2026-12-16

## Summary
On x86_64, `x86_64_fdes` (`source/obj/tccdbg.c:1185`) emits FDEs assuming a standard `%rbp` frame for every `STT_FUNC` symbol in `symtab_section`, including symbols already loaded from `crt1.o` (`_start`) and `crti.o` (`_init`, `_fini`) that already carry `.eh_frame` FDEs. `tcc_eh_frame_hdr` (`source/obj/tccdbg.c:1405`) indexes both the original `crt1.o` FDE (which sets `DW_CFA_undefined: r16 (rip)` after `xor %ebp, %ebp`) and the bogus `rbp`-frame duplicate into `.eh_frame_hdr`. At runtime, `backtrace()` (via `libgcc_s` binary search on `.eh_frame_hdr`) picks the bogus duplicate FDE for `_start`, computes `CFA = %rbp + 16 = 16`, and segfaults dereferencing `0x8`.

## Reproducer
`out/eh3_bt.c` (x86_64 mode):
```c
#include <stdio.h>

extern int backtrace(void **buffer, int size);

__attribute__((noinline)) int leaf(int n) {
    void *buf[16];
    int k = backtrace(buf, 16);
    return k >= 3 ? n + 1 : -1;
}

__attribute__((noinline)) int mid(int n) {
    return leaf(n) + 10;
}

int main(void) {
    printf("%d\n", mid(5));
    return 0;
}
```

| build | result |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `16` (rc 0) |
| x86_64-tcc -O0 (judge: `o0`) | SIGSEGV (rc 139, empty output) |
| x86_64-tcc -O1, -O2, -Os | SIGSEGV (rc 139, empty output) |
| x86_64-tcc -O0 -no-pie | SIGSEGV (rc 139, empty output) |

## Root cause
Pass: none (TU end / link step, every `-O` level).
`source/obj/tccdbg.c:1190` (`x86_64_fdes`): loops `for (int i = 1; i < n; i++)` over the entire `symtab_section`, including pre-existing `crt1.o` (`_start`) and `crti.o` (`_init`, `_fini`) symbols, emitting duplicate `%rbp`-frame FDEs (`x86_64_fde`).
`source/obj/tccdbg.c:1434-1475` (`tcc_eh_frame_hdr`): adds every FDE in `.eh_frame` to the search table without deduplicating identical PC ranges.

Missing condition: `x86_64_fdes` may only emit FDEs for functions compiled by tcc in the current translation unit (not symbols from pre-loaded `.o`/`.a` files that already have `.eh_frame` entries), and `tcc_eh_frame_hdr` must not insert duplicate search-table entries for the same PC range.

## Regression lock
none

## Likely fix
Record `symtab_section->sh_offset / sizeof(ElfW(Sym))` (or skip symbols that already lie inside an existing `.eh_frame` FDE range) so `x86_64_fdes` only emits FDEs for functions from the current tcc compilation unit, and deduplicate overlapping/identical `pc_offset` entries in `tcc_eh_frame_hdr` (keeping the first/loaded FDE).

**Fix complexity:** S
