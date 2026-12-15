# An `.init_array.*` entry declared `aligned(8)` gets a zero entry appended: startup calls NULL

**Status:** open · **Severity:** correctness (valid program faults at startup) · **Found:** 2026-12-14 (Sonnet review of `layout_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`layout_sections` rounds every allocated section's `sh_size` up to the section alignment (source/obj/tccelf_layout.c:903).
For a section the runtime walks as an array of pointers (`.init_array*`, `.fini_array*`, `.preinit_array*`) the
padding becomes an extra zero element between `__init_array_start` and `__init_array_end`, and startup calls it.

## Reproducer
`out/ia.c`:
```c
#include <stdio.h>
static int order[4], n;
static void first(void) { order[n++] = 1; }
static void second(void) { order[n++] = 2; }
typedef void (*fn)(void);
__attribute__((section(".init_array.00200"), used, aligned(8))) static fn e1 = first;
__attribute__((section(".init_array.00300"), used)) static fn e2 = second;
int main(void)
{
  printf("%d %d %d\n", n, order[0], order[1]);
  return 0;
}
```

| build | output |
|---|---|
| gcc, clang | `2 1 2` |
| tcc -O0 (judge `o0`), -O1 | exit 1, no output, `HardFault: PC=0x00000000` |

The control `out/ia_ctl.c` (the same program without `aligned(8)`) is `same`. The linked ELF (`readelf -S`) has
`.init_array.00200` at 0x10005448 size 8 (one 4-byte pointer plus 4 bytes of padding) and `.init_array.00300` size 4.
The fault is in the link step, so every -O level is affected (-O0 and -O1 run).

## Root cause
Pass: none (link step). source/obj/tccelf_layout.c:903 (`layout_sections`): `s->sh_size = (s->sh_size + align) & ~align;`
is applied to every section, including those whose content is an array of 4-byte elements; the next section starts
after the padded size.

Missing condition: the size of a section that is an array of function pointers (SHT_INIT_ARRAY / SHT_FINI_ARRAY /
SHT_PREINIT_ARRAY) is not changed by its alignment; only its start address is aligned.

## Regression lock
none

## Likely fix
Do not round `sh_size` for SHT_INIT_ARRAY / SHT_FINI_ARRAY / SHT_PREINIT_ARRAY (or round only where the padding is
needed to open a new segment). The next section's start is aligned by line 899 anyway.

**Fix complexity:** S
