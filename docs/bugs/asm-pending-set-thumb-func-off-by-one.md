# `asm_resolve_pending_sets` adds the Thumb bit when resolving `.set alias, later_func + N`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `asm_resolve_pending_sets`; forward sibling of `asm-set-thumb-function-symbol-off-by-one.md`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When `.set alias_off, later_func + N` is written before `later_func` is defined as a Thumb `STT_FUNC` symbol, `asm_resolve_pending_sets` adds `p->addend` to the raw `te->st_value` (which carries bit 0, the Thumb interworking bit), placing `alias_off` one byte past the target offset (`N + 1`). This is the deferred-resolution sibling of `docs/bugs/asm-set-thumb-function-symbol-off-by-one.md` (which only covers `set_symbol` when `func` is already defined).

## Reproducer
`out/t05b_pending_set_later_thumb_func_off_by_one.c` (fails at every -O level, judged at `-O0`):

```c
// expect: 4 0
#include <stdio.h>

__asm__(
    ".text\n"
    ".thumb\n"
    ".balign 4\n"
    ".set alias_off, later_fn + 4\n"
    ".balign 4\n"
    ".type later_fn, %function\n"
    "later_fn:\n"
    "  nop\n"
    "  nop\n"
    "  bx lr\n"
    ".data\n"
    ".global pair_ptrs\n"
    "pair_ptrs:\n"
    "  .long alias_off, later_fn\n"
    ".text\n"
);

extern unsigned pair_ptrs[2];

int main(void) {
    unsigned base = pair_ptrs[1] & ~1u;
    unsigned off = pair_ptrs[0] - base;
    printf("%u %u\n", off, pair_ptrs[0] & 1u);
    return 0;
}
```

Output:
- expected (`arm-none-eabi-as` agrees): `4 0\n`
- `tcc -O0`: `5 1\n`

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:160` (`asm_resolve_pending_sets`): `ae->st_value = p->addend + te->st_value;` uses raw `te->st_value` instead of `asm_sym_offset(te)` when `p->addend != 0` (or for non-function `.set` offset arithmetic).

Missing condition: resolving a `.set` with an addend against a Thumb `STT_FUNC` symbol must use the symbol's section offset excluding the Thumb bit (`asm_sym_offset(te)`).

## Regression lock
none

## Likely fix
Use `asm_sym_offset(te)` when `p->addend != 0` (or consistently with `set_symbol` once `asm-set-thumb-function-symbol-off-by-one.md` is fixed; note `.thumb_set` / zero-addend function aliases must preserve bit 0 when `STT_FUNC`).

**Fix complexity:** S
