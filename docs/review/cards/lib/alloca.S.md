# lib/alloca.S

## `alloca`

- hash: 67ab455606
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Runtime helper in `lib/alloca.S` (deciding) that subtracts `r0` bytes from `sp`, aligns the result down to 8 bytes, updates `sp`, and returns the new `sp` in `r0`.

**Needs.**
1. Target symbol `alloca` is encoded as Thumb-2 with bit 0 set on Cortex-M33 (`armv8m-tcc`).
2. `sp - r0` does not underflow or overflow the stack, and `[r0, old_sp)` is writable without overwriting caller data.
3. The returned pointer and new `sp` are 8-byte aligned (`(r0 & 7) == 0`), even for `size == 0` or unaligned `size`.
4. Caller maintains a frame pointer (`r7`), does not use `sp`-relative addressing for locals or outgoing/saved call slots after `alloca`, and restores `sp` from FP on return.

**Checked by.**
1. `lib/alloca.S:76` (`.type alloca, %function` assembled by `armv8m-tcc` sets ELF bit 0; no `.thumb`/`.thumb_func` directive in `lib/alloca.S`).
2. NOTHING (no stack-limit or wraparound check).
3. `lib/alloca.S:78-80` (`sub r0, sp, r0; bic r0, r0, #7; mov sp, r0`).
4. NOTHING in `lib/alloca.S`; `source/frontend/gen/builtin/fp.c:35-42` intentionally routes C `alloca`/`__builtin_alloca` to `VLA_ALLOC` instead of `lib/alloca.S` because `func_dynamic_sp` is not set for library calls (`source/frontend/gen/builtin/call.c:1876` only sets `force_frame_pointer` for literal `"alloca"`).

**Tried.**  `t04_alloca_basic.c`, `t08_alloca_stack_args.c`, `t10_bounds_ubsan.c`, `t11_alloca_ubsan_ssp.c`, `t13_plain_alloca.c`, `t14_ssp_omit_fp.c`, `t15_omit_fp_alloca.c`, `t16_builtin_side_effect.c`, `t17_nobuiltin.c` all returned `same` via `VLA_ALLOC` lowering; a direct `__asm__("alloca")` call from a C function without `func_dynamic_sp` fails at `-O0` as documented by `fp.c:35-38`.

**Open.**  `lib/alloca.S` cannot be called safely from normal C functions on ARMv8-M (direct `__asm__("alloca")` callers lack FP/dynamic-SP handling); no line counts reported for `lib/*.S` by `judge`.
