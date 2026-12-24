# lib/va_list.c

## `va_struct`

- hash: c7d8a4099b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates registers from `ap` for a `<= 16`-byte SysV aggregate (`ngp` GPRs, `nsse` XMM slots) when all eightbytes fit in `reg_save_area`, gathers split/SSE eightbytes into the first consumed 16-byte XMM slot when needed, and returns its address (or `0` if spilled to the overflow area).

**Needs.**
1. `size` is in `1..16`, so `n = (size + 7) / 8` is `1` or `2`.
2. Bits `0..n-1` of `sse` match whether each eightbyte was passed in XMM (`1`) or GPR (`0`).
3. Both register banks must have enough remaining slots (`ap->gp_offset + 8 * ngp <= 48` and `ap->fp_offset + 16 * nsse <= 176`); otherwise the caller put the whole struct in the stack overflow area and `ap` offsets stay unchanged.
4. `reg_save_area` holds GPRs at `+0..+47` (stride 8) and XMMs at `+48..+175` (stride 16, low 8 bytes live).
5. Writing the gathered 16 bytes into `fp[0..15]` does not clobber any still-live XMM slot or subsequent `va_arg`/`va_copy` read.

**Checked by.**
1. `source/frontend/gen/expr/primary.c:1475,1479` (`x86_64_struct_eightbytes` checks `size <= 0 || size > 16`; complex checks `va_size <= 16`).
2. `source/frontend/gen/expr/primary.c:1475-1482` and `source/backend/arch/x86_64/x86_64.c:129-145,164-182`.
3. `lib/va_list.c:43` (`if (ap->gp_offset + 8 * ngp > 48 || ap->fp_offset + 16 * nsse > 176) return 0;`), matching `x86_64.c:168`.
4. `source/backend/arch/x86_64/x86_64-gen.c:1163-1185,4929-4936`.
5. `lib/va_list.c:46-47,53-58` (`fp_offset` is already advanced by `16 * nsse`; `e0`/`e1` are staged in temporaries before writing `fp[0..15]`).

**Tried.**  `out/p03_va.c`, `out/p10_va_edges.c`, `out/p14_va_complex.c` (verdict `same` under `DIR/judge`).

**Open.**  `lib/va_list.c` is `#if defined __x86_64__` only; because `DIR/judge` runs this mixed-file group on `armv8m-tcc`, `va_struct` was not executed on `x86_64-tcc` by `DIR/judge`.

## `__va_arg`

- hash: 8fd8aff9d2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a pointer to the next variadic argument of kind `arg_type`, `size`, and `align` from `ap->reg_save_area` or `ap->overflow_arg_area` and advances `ap`.

**Needs.**
1. `arg_type` is one of `__va_gen_reg`, `__va_float_reg`, `__va_stack`, or `__va_struct_reg | (sse_mask << 2)`.
2. In `__va_gen_reg`, `ap->gp_offset + size <= 48` checks contiguous GPR slots (with `size` rounded up to 8).
3. In `__va_float_reg`, `ap->fp_offset` is not advanced unless all required XMM slots (`1` for `size == 8`, `2` for `size > 8`) fit below `128 + 48`.
4. In `use_overflow_area`, `ap->overflow_arg_area` is aligned up to `max(align, 8)` before advancing by `size` (or `size` is a multiple of `align`).
5. `primary.c` passes `va_size` and `va_align` matching the caller's SysV layout (`x86_64.c:197-202`).

**Checked by.**
1. `source/frontend/gen/expr/primary.c:1464-1492` (`lib/va_list.c:103-104` aborts on unknown kind).
2. `lib/va_list.c:70,75`.
3. Partial: `lib/va_list.c:83-86` for `size == 8`; for `size != 8` (`lib/va_list.c:85,88-95`), `ap->fp_offset += 16` runs BEFORE checking whether a second XMM slot is available (`ap->fp_offset < 128 + 48`), which would corrupt `ap->fp_offset` on fallback to `use_overflow_area` (currently unreachable because `primary.c` routes `> 8`-byte floats/complex/structs to `__va_struct_reg` or `__va_stack`).
4. Partial: `lib/va_list.c:99-101` adds `size` before aligning to `align` and returns `overflow_arg_area - size`; holds only when `size` is a multiple of `align` (true for standard C types via `type_size`).
5. `source/frontend/gen/expr/primary.c:1452,1491-1492` and `source/backend/arch/x86_64/x86_64.c:197-202`.

**Tried.**  `out/p03_va.c`, `out/p10_va_edges.c`, `out/p14_va_complex.c` (verdict `same` under `DIR/judge`).

**Open.**  `lib/va_list.c` is `#if defined __x86_64__` only; because `DIR/judge` runs this mixed-file group on `armv8m-tcc`, `__va_arg` was not executed on `x86_64-tcc` by `DIR/judge`.
