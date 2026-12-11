# source/backend/arch/arm/arm_aapcs.c

## `tcc_abi_classify_argument`

- hash: 74bccf44ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: fact

**Says.**  Given the running layout (NCRN, NSAA, VFP bitmap) and an argument description, returns where AAPCS32 / AAPCS-VFP puts the argument and advances the layout.

**Needs.**
1. Caller and callee describe the same C type with the same kind, size and alignment.
2. `alignment` is the AAPCS natural alignment of the type (>= 8 stays >= 8).
3. `is_variadic` is true for every call of a variadic function.
4. `hard_float` agrees between caller and callee.
5. A 64-bit scalar or 8-aligned composite starts in an even register. On the stack the NSAA is rounded to 8 if the argument's natural alignment is 8 or more, else to 4 (never to 16 or higher).
6. A composite splits between r0-r3 and stack only while NSAA == SP; after a stack argument no core register is reused.
7. VFP candidates back-fill; the first failure closes the bank and uses no core register.
8. `hfa_count` / `hfa_base` name exactly the homogeneous float aggregates and complex float/double.
9. `stack_size` is NSAA rounded up to 8.

**Checked by.**
1. NOTHING. Two separate builders (arm-thumb-callsite.c: thumb_build_call_layout_from_ir, params.c: tcc_ir_param_abi_desc) disagree for `_Complex char/short`.
2. NOTHING above 255: both builders cast to uint8_t, so 256 becomes 0 and line 60 makes it 4.
3. NOTHING for indirect calls: arm-thumb-callsite.c: thumb_call_layout_abi_flags (sym == NULL means non-variadic).
4. callsite flags and params.c:38 both test ARM_HARD_FLOAT; __aeabi_* names are excluded on the caller side only (reserved names).
5. Even register: 127, 162. Stack: 139 (64-bit scalar, always 8), 209 (word), 59-60 with 161 and 190 (composite: its alignment clamped to 4..8), 116 (VFP candidate, same clamp). 182 only ever rounds 0. For composites and VFP candidates this is right only if need 2 holds.
6. 143, 172, 194, 213
7. 92-120
8. arm-thumb-emit.c: gfunc_hfa (hfa_scan not reviewed)
9. 121, 217

**Tried.**
- 1: out/cshort.c, out/cchar.c: `o0`, WRONG. `f(_Complex short a, int b, c, d, e)` prints `3 4 1 10 11 12`, host `3 4 10 11 12 13` (char: `3 4 30474240 10 11 12`). The call site gives size 8 (2 regs, elem_size 4 for any non-64-bit complex); the callee gives type_size 2 or 4 (1 reg).
- 2: out/va256.c (`struct { _Alignas(256) int x; }` through `...`): `o0`, WRONG, `1 0 0`, host `1 5 6`. out/hf.c c2: tcc passes it in r1-r3, gcc in r2-r3.
- 3: out/hf.c c3, `-mfloat-abi=hard`, disassembly only: `pv(1, 2.0)` through `void (*)(int, ...)` puts the double in d0, gcc in r2:r3. out/fptrva.c: `same`, but the judge builds soft-float, so it proves nothing about this.
- 4: not run.
- 5: out/bigalign.c (8-aligned struct after an odd register): `same`. out/nsaa.c (8- and 16-aligned structs and a 4-aligned one onto the stack after an odd number of words): `same`. out/vansaa.c (the same through `...`): `same`.
- 5: out/abi5.c, soft-float disassembly: stack offsets equal arm-none-eabi-gcc's, including `aligned(8)` on a struct type (4-rounded) and an `aligned(4)` long long (8-rounded).
- 5, 6: out/hf2.c, hard-float disassembly: a double spilled after a float is rounded to offset 8, and a 20-byte struct after that goes wholly to the stack, as gcc does (lines 116, 172).
- 6, 9: out/split.c (struct split over r1-r3 and stack; 16-byte struct after two words): `same`.
- 7: out/hf.c c1, hard-float disassembly: the placement of float/double/HFA with back-fill and an HFA on the stack matches arm-none-eabi-gcc. One signature only.

**Open.**
- The judged failures are `o0` (tcc -O0 already differs from the hosts), not `hit`; run on QEMU they are wrong at
  -O1, -O2 and -Os too. Filed by hand (the tool files only `hit` programs): need 1 (out/cshort.c, out/cchar.c) as
  docs/bugs/complex-narrow-int-argument-size-differs-caller-callee.md; need 2 (out/va256.c) as
  docs/bugs/abi-argument-alignment-256-truncated-to-zero.md. Need 1 is not complex-narrow-int-arith-wrong.md (that one
  is arithmetic). Need 3 (out/hf.c c3, indirect variadic call) is from disassembly only, with no judged program: not filed.
- Likely fixes, all S and all outside this function: build the call-site complex size from the element type; keep alignment wider than uint8_t or cap it at 8; take variadic-ness from the callee operand's function type on indirect calls.
- Weak on VFP: lines 88-122 never ran under the judge (soft-float only). The split lines 177-186 ran only in out/split.c.
- Lines 39-49 raise `capacity` without allocating (realloc commented out); not traced whether any user trusts it.
- Not tried: empty structs, HFA detection (hfa_scan), sret shift.
