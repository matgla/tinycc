# entry_store Phase 3c forwards an untruncated wider constant stored to a narrow struct field

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (testing `sl_fwd_narrow_demand_only`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When an untruncated integer constant (`0x1234`) is stored to a narrow (`INT8` / `INT16`) struct field in the entry basic block, `tcc_ir_opt_entry_store_prop` (`source/opt/flat/memory/entry_store_prop.c`) Phase 3c forwards the raw stored immediate directly into a matching-width load without truncating and extending it to the access width and signedness.

## Reproducer
`out/t01_sl_narrow_jumpif.c` (minimal function `test_jumpif_u8`):
```c
#include <stdint.h>
#include <stdio.h>

struct S { uint8_t a; int8_t sa; uint16_t b; int16_t sb; };
volatile uint32_t g_sink;

__attribute__((noinline)) int test_jumpif_u8(int cond) {
  struct S s;
  s.a = 0x1234;
  int v = s.a;
  g_sink = (uint8_t)v;
  if (cond)
    return v;
  return 0;
}
```
Output:
- Host (`clang -fsanitize=address,undefined`, `clang -O2`, `gcc -O2`) and `tcc -O0`: `52 0 -124 9029 9 43981` (`test_jumpif_u8(1)` returns `52` = `0x34`)
- `tcc -O1`, `-O2`, `-Os`: `4660 0 -124 9029 9 43981` (`test_jumpif_u8(1)` returns `4660` = `0x1234`)
- `TCC_DISABLE_PASS=entry_store`: `52 0 -124 9029 9 43981`

## Root cause
`source/opt/flat/memory/entry_store_prop.c:626,635,1611-1616` (`tcc_ir_opt_entry_store_prop`, Phase 3c):
The front end stores `0x1234` (`#4660`) into `s.a` (`StackLoc[-8]` with `IROP_BTYPE_INT8`, `is_unsigned = 1`) without pre-truncating the immediate, relying on the 8-bit store width. Phase 1 records `estores[k].value = src1` (`#4660`), and Phase 3c (`entry_store_prop.c:1615`) replaces `V0 <-- StackLoc[-8] [LOAD]` with `V0 <-- #4660 [ASSIGN]` directly even though `read_btype` is `IROP_BTYPE_INT8`.

Missing condition: when forwarding an immediate stored to a sub-32-bit slot (`INT8` / `INT16`), the forwarded immediate must be masked to the width of `read_btype` and sign-extended when `!src1.is_unsigned`.

## Regression lock
None yet.

## Likely fix
In `tcc_ir_opt_entry_store_prop` (`entry_store_prop.c:1611-1616`, and similarly any other immediate-forwarding path in Phase 3/3c for sub-32-bit slots), when `read_btype` is `IROP_BTYPE_INT8` or `IROP_BTYPE_INT16`, mask `(uint32_t)imm` to `8`/`16` bits and arithmetic-shift sign-extend if `!src1.is_unsigned`, creating `irop_make_imm32(-1, narrow, read_btype)`.

**Fix complexity:** S
