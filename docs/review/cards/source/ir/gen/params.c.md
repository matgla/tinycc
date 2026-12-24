# source/ir/gen/params.c

## `tcc_ir_params_process_struct`

- hash: 3c4c6515d0
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Declares one by-value struct/complex parameter: spills its register words (and copies its short stack part) into a frame home through PARAM vregs, or leaves a long straddling struct / a wholly stack struct in place, then pushes the symbol and records the IRParamForm.

**Needs.**
1. Home slot is big enough and aligned (size rounded to 4, or 8 on x86_64; `& -slot_align`), and disjoint from other locals.
2. One PARAM vreg per register word, with `incoming_reg0` equal to the ABI register (including after the even-register skip), so the register allocator does not reassign it.
3. Each register word is stored at struct_slot + 4*w; stack words are loaded from `stack_off + 4*w` and stored right after the register words.
4. The in-place split (push_arg_regs) is chosen only when the stack part is longer than the limit, stack_off==0 and not variadic; later stack parameters add 16 (param_stack_off) and the offsets stay non-negative.
5. Stack-passed params are marked incoming_stack, a VFP-candidate HFA on the stack gets use_vfp only under hard-float and non-variadic.
6. A volatile param keeps VT_VOLATILE on its symbol.
7. The IRParamForm (HOME/MEM) matches the layout, since param_home_fwd, SRA and regalloc_entry rely on it: the home words are only entry stores of the PARAM values, and later passes must treat the home as an ordinary mutable local.
8. Unnamed parameter gets a fresh anon symbol.
9. VFP words (hard-float HFA/complex) are float PARAM vregs with raw words moved.

**Checked by.**
1. params.c:472-475 (align_up, `& -slot_align`); frame allocator for disjointness.
2. params.c:484-488, 534, 603-605 (incoming_reg0 from loc_info->reg_base + w, reg_base from the ABI classifier).
3. params.c:500, 616, 633, 644.
4. params.c:557-558 plus 363 (param_stack_off).
5. params.c:349-356, 680-685.
6. params.c:418-423.
7. NOTHING in this function for mutability: the home is an ordinary local and the consumer pass (param_home_fwd, entry_store_prop.c) must keep the writes. It does not: see the known bug below.
8. params.c:507-509 etc.
9. params.c:527-549 (not run: judge builds soft-float).

**Tried.**
- Struct sizes 1..40 words 3,5,6,7,9,13,24,30,40, packed, aligned(8)/aligned(16), complex, volatile, after 0..3 int args, one to three struct params, varargs, alloca, setjmp, recursion, address-taken, copy/return of the param: out/a1-a4, b2, f1, all "same" (105 of 140 lines ran).
- Found the miscompile in out/b1.c (swp) and out/e1.c: a direct word write `s.a[1]=a` to a REG_STACK home followed by a read after another local's address is taken: param_home_fwd forwards P3 over the STORE_INDEXED. This is the known bug param-home-fwd-ignores-derived-pointer-store.md, not new. Fault is in the pass, not in this function.

**Open.**
- Hard-float paths (VFP_REG, HFA on stack, use_vfp) and x86_64 branch were not run: judge is soft-float ARM only. Lines 420-422 ran only via volatile; lines 524-554, 682-684 never ran.
- Why e3 (c+=d without &c) does not hit while e1 does was not investigated (pass-side).
- Alignment of aligned(16) params under the in-place push was not checked.

## `tcc_ir_params_add_hidden_sret`

- hash: 1cd0ba0526
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For a struct/complex result it either reserves a frame slot and stores the incoming hidden pointer (first parameter vreg) into it, or, for a hard-float result in s0..s7, reserves a result buffer and stores its address in the slot; a result returned in registers gets nothing.

**Needs.**
1. Callee, call site and `return` classify the result the same way (registers / s0..s7 / hidden pointer), variadic included.
2. A function using the r0/r1 convention (regpair) never gets here.
3. The hidden pointer takes r0 (and the first param vreg); explicit arguments are classified from r1. The s0..s7 case takes neither.
4. The func_vc slot overlaps no other object (static chain, variadic save area) and is non-zero.
5. The slot is written once at entry, before anything can clobber r0, and nothing else writes it.
6. s0..s7: the buffer holds the whole value, every `return` writes it, and it is loaded after all cleanups.
7. A naked function (no frame) gets no entry code that touches the stack.
8. The hidden pointer is used exactly when the platform ABI (GCC) uses one.

**Checked by.**
1. params.c:87, 89; the same gfunc_sret / gfunc_sret_vfp_words in builtin/call.c:1628-1632 and stmt/ret.c:232.
2. params.c:54-55. `fsym->type.ref == sym` holds for both callers (function.c:1092, 1953 pass &sym->type after setting cur_func_sym).
3. params.c:64-65, 140.
4. params.c:43, 45, 48-49, 136.
5. params.c:152 (params added before the entry hook); the slot has no C name.
6. params.c:96-97 (size of the full type); function.c:1296-1304.
7. params.c:103 for the s0..s7 path only. Hidden-pointer path (140-152): NOTHING.
8. NOTHING for a zero-size struct: gfunc_sret returns 0 for size 0.

**Tried.**
- 1-5: va.c (variadic sret with long long/double varargs; long long after the hidden pointer): same.
- 1-5: misc.c (setjmp, recursion, _Complex double/float/int): same.
- 5: instr.c (-finstrument-functions with a VLA): same.
- 6: hfa.c, hfa2.c: same, but the judge forces -mfloat-abi=soft, so lines 96-122 did not run. Proves nothing for 6.
- 6: hfains.c compiled with -mfloat-abi=hard at -O0/-O2, disassembly read only (plain and nested HFA return): looks right.
- 7: naked.c compiled only: -O0 emits `str.w r0, [sp, #-4]` before the asm body; -O1/-O2 emit nothing. The write is below sp and no live data was seen to be hit; not judged.
- 8: empty.c, `struct E f(int x, int *p)` with `struct E {}`: arm-none-eabi-gcc takes x in r0 and p in r1, tcc takes them in r1 and r2. Disassembly only. The judge builds one unit with tcc on both sides, so it cannot show this; no report filed.

**Open.**
- Condition 8: an ABI mismatch with GCC-built objects for empty-struct returns (call side and gfunc_sret, not only this function). Needs a two-compiler link test.
- Condition 7: stray store below sp in a naked struct-returning function at -O0.
- The s0..s7 path (96-122) never ran under the judge. Line 134 (TCC_SRET_HOME_SLOT experiment) not run.
- Nested struct-returning functions (static chain + hidden pointer) were not run: the judge rejects GNU nested functions (clang host).

## `tcc_ir_params_add`

- hash: ce4e8282e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets the frame/param state for a function definition, reserves the static-chain and hidden-sret slots, and runs the classifier over the parameters.

**Needs.**
1. loc starts at -28 (variadic) or 0, then at most -PTR_SIZE with a static chain
2. next_reg=1 only when a real hidden pointer arrives (not vfp-returned, not regpair)
3. the regpair decision matches what callers use

**Checked by.**
1. lines 42, 48-49.
2. lines 54-55, 64-65 (func_vc != 0 && !vfp_ret_words).
3. gfunc_regpair_ret is cached in fsym->a.regpair_ret (arm-thumb-emit.c).

**Tried.**  p1 (130 int params), p2/p3 (sret and regpair struct returns): same.

**Open.**  The x86_64 branch (73-75) was not run.

## `tcc_ir_params_process_arguments`

- hash: 6ade32b72b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts the parameters, allocates ir->param_forms, and processes each parameter with pf_cur set.

**Needs.**
1. parameters_count must hold the count
2. param_forms has an entry for every index it is indexed with

**Checked by.**
1. line 171 casts to int8_t: NOTHING for more than 127 parameters.
2. line 181 guards with arg_index < 127, but the allocation is arg_count entries.

**Tried.**  p1: 130 int parameters (read a0, a127..a129): same, so the truncation did not matter there.

**Open.**  Whether parameters_count is read as a signed value elsewhere.

## `tcc_ir_params_sret_shift_moves`

- hash: 3fe9102caf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the register moves that turn a call with a hidden sret pointer in r0 into the same call without it, or -1.

**Needs.**
1. every argument is wholly in registers under both layouts
2. ascending order is safe for overlapping moves: dst <= src
3. the number of moves is at most max

**Checked by.**
1. line 287 (kind equal and REG or VFP_REG); REG_STACK gives -1.
2. line 294 (b.reg_base > a.reg_base gives -1).
3. line 299.

**Tried.**  p3: int/long long/int arguments with direct calls, 23 of 27 lines ran: same. A pointer-taken function was never eligible in p2.

**Open.**  Struct arguments and hard-float arguments were not run. Variadic functions are excluded by FUNC_NEW.

## `tcc_ir_params_process_single`

- hash: bd773e2167
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies one parameter and dispatches to the struct or scalar handler.

**Needs.**
1. size and alignment come from type_size
2. tracking is updated before dispatch

**Checked by.**
1. line 319-321.
2. line 327.

**Tried.**  covered by p1-p3.

**Open.**  nothing

## `params_mark_stack`

- hash: ecc730682c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the PARAM vreg's live interval as incoming on the stack.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial).

**Tried.**  none

**Open.**  nothing

## `param_stack_off`

- hash: 9a3847e908
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stack offset of a parameter, plus 16 when r0-r3 are pushed.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial).

**Tried.**  none

**Open.**  nothing

## `tcc_ir_params_update_tracking`

- hash: bfd88fd88f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Raises named_arg_reg_bytes and named_arg_stack_bytes to cover the argument's location.

**Needs.**
1. reg and stack extents grow monotonically
2. registers skipped by alignment count as named

**Checked by.**
1. lines 374, 380, 383, 390.
2. lines 401-403.

**Tried.**  p1-p3 (non-variadic); no variadic program with REG_STACK or an 8-aligned skip was run.

**Open.**  The variadic va_start interaction with REG_STACK.

## `tcc_ir_params_process_scalar`

- hash: 6d0fae3c6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes the scalar parameter symbol with its register or stack home and records its IRParamForm.

**Needs.**
1. variadic register parameters are homed in the save area at reg_base*4
2. a volatile parameter keeps its qualifier
3. stack parameters are marked incoming_stack

**Checked by.**
1. lines 706-709.
2. lines 697-698.
3. lines 729-730.

**Tried.**  p1-p3 (register and stack parameters): same.

**Open.**  Line 722 `sym->r |= ~(...)` is odd; its use was not traced.

## `tcc_ir_local_add`

- hash: aa265c1612
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates an aligned frame slot for a local symbol and pushes it.

**Needs.**
1. loc is aligned to the type's alignment
2. the symbol is a local lvalue

**Checked by.**
1. line 749.
2. line 753.

**Tried.**  No program can reach it: the tree has no caller (only the declaration in source/ir/core.h:62); dead code.

**Open.**  Whether it should be deleted.

## `tcc_ir_param_abi_desc`

- hash: 4de7d87810
- status: draft
- report: complex-narrow-int-argument-size-differs-caller-callee.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Builds the `TCCAbiArgDesc` (kind, byte size, alignment, scalar float flag, and HFA count/base) describing how the ABI passes a parameter of `type`.

**Needs.**
1. `desc->alignment` must be at least 1 and must not wrap modulo 256 when stored in `uint8_t` (e.g. `_Alignas(256)` on a composite).
2. Composite natural alignment for ARM AAPCS must match member types (not outer struct `aligned` attribute) and agree with the call site (`arm-thumb-callsite.c: irop_aapcs_alignment`).
3. Complex types (`_Complex`) must agree in size and alignment between callee (`tcc_ir_param_abi_desc`) and call site (`arm-thumb-callsite.c`).
4. `_Complex` and `VT_STRUCT` must keep `is_float == 0` so they are classified via `hfa_count`/`hfa_base` rather than as scalar floats, while HFA structs and `_Complex float`/`_Complex double` populate `hfa_count`/`hfa_base` via `gfunc_hfa`.
5. 64-bit scalars (`long long`, `double`, ARM `long double`, `_BitInt(33..64)`) must select `TCC_ABI_ARG_SCALAR64` with `size = 8`, and 32-bit/narrower scalars `TCC_ABI_ARG_SCALAR32` with `size = 4`.

**Checked by.**
1. `params.c:192-193` (`if (align < 1) align = 1`), `params.c:213-214` (clamps `arg_align > 8` to `8` for `VT_STRUCT` on ARM); NOTHING for `VT_COMPLEX` / scalar branches (`params.c:231, 237, 243`) and `VT_STRUCT` on x86_64 (`params.c:205`), though `type_size` only returns alignments `<= 16` for non-structs.
2. `params.c:207-208` (`ctype_aapcs_alignment`, matching `irop_aapcs_alignment`); note open `aapcs-member-alignment-ignores-nested-type-align-and-bitfield.md` in `ctype_aapcs_alignment`.
3. NOTHING (`params.c:229-231` uses `type_size` = 2/4 for `_Complex char`/`_Complex short`, whereas `arm-thumb-callsite.c:270-274` forces `elem_size = 4`, `size = 8`: open `complex-narrow-int-argument-size-differs-caller-callee.md`).
4. `params.c:248-255` (`!(type->t & VT_COMPLEX) && (type->t & VT_BTYPE) != VT_STRUCT`, then `gfunc_hfa`).
5. `params.c:233-244` (`tcc_ir_type_is_64bit(type->t)`, which checks `VT_LLONG`/`VT_DOUBLE`/`VT_LDOUBLE`; `_BitInt(33..64)` uses container `VT_LLONG`).

**Tried.**  `out/param_bitint.c`, `out/param_vector.c`, `out/param_hfa_complex.c`, `out/param_align16_sret.c`, `out/param_cx_ll_clean.c` (all `same`; combined coverage 30 of 31 lines of `tcc_ir_param_abi_desc`, all except fallback `193`). `out/param_complex_variants.c` hit `o0` due to open `complex-llong-const-op-const-lowered-as-scalar.md` in `main`; `out/param_cx_ll_clean.c` passed.

**Open.**  x86_64 branches (`params.c:202-206, 218-224, 256-271`) were not executed under the ARMv8-M judge.
