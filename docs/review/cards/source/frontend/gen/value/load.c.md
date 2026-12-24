# source/frontend/gen/value/load.c

## `gaddrof`

- hash: 419f7631ba
- status: draft
- report: const-init-buffer-survives-self-initializer-addrof.md, vla-ternary-takes-slot-address.md, const-init-buffer-survives-interior-address-escape.md, vla-address-of-gives-slot-address.md, cleanup-of-vla-gets-slot-address.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Converts the lvalue on `vtop` into its address rvalue (clearing `VT_LVAL` and `member_align`), invalidating matching `const_init` tracking and emitting `LOAD` for `VT_LLOCAL` or `LEA` for `VT_LOCAL`/`VT_PARAM`.

**Needs.**
1. `vtop` represents an addressable lvalue (or local array/function designator) rather than a non-symbol `VT_CONST` rvalue or already computed `r == 0` value.
2. Any tracked `const_init` local overlapping the taken address `[s->c, s->c + const_init_size)` — including interior offsets, overlapping syms, and user `&` inside the object's own initializer — must have `const_init_valid` cleared.
3. For a `VT_VLA` (or `struct_has_vla_member` local), the address of the object is the base pointer loaded from its frame slot, not `LEA` of the slot itself.
4. `nocode_wanted` suppresses `LOAD`/`LEA` emission only when code generation is truly suppressed (not reachable via a label).
5. For `VT_LLOCAL`, `vtop->type` must be a pointer type so `pointed_type(&vtop->type)` is valid and `tcc_state->ir` is non-NULL.
6. For `VT_PARAM` with `(r & VT_VALMASK) < VT_CONST`, `vtop->vr` must be marked `addrtaken` and `src.c.i` (if nonzero) handled by `LEA`.
7. `vtop->member_align` (and `sso_reversed` if carried into pointer arithmetic) must not leak member alignment/storage-order attributes onto the resulting pointer.

**Checked by.**
1. Callers (`expr/unary.c: unary_take_address` calls `test_lvalue()`; `expr/cond.c` checks `VT_LVAL` / `VT_ARRAY`).
2. `load.c:119-136` checks `(VT_LOCAL | VT_LVAL)`, skips `const_init_in_progress` (line 128 — NOTHING for user `&` in own initializer), tests exact `(int)s->c == off` (line 130) and `break`s (line 133 — NOTHING for interior/overlapping syms).
3. `expr/unary.c:172` and `expr/primary.c:297` guard `struct_has_vla_member` only; NOTHING for `VT_VLA` in `gaddrof`, `expr/unary.c:176`, `stmt/cleanup.c:138,313`, or `load.c:571-575` (`gv` via `cond.c`).
4. `load.c:144,181,211` check `nocode_wanted`.
5. `load.c:142-175` — NOTHING checks `tcc_state->ir != NULL` or `vtop->type.ref != NULL` before `pointed_type`; in IR mode `VT_LLOCAL` is never produced by the frontend (legacy path).
6. `load.c:209-237` converts `src.r = VT_LOCAL | VT_PARAM`, and `ir/gen/put.c:371` sets `addrtaken` on `LEA` `src1->vr`.
7. `load.c:140` clears `vtop->member_align`; `expr/unary.c:149` blocks non-const `sso_reversed` `&`; NOTHING clears `sso_reversed` on `VT_CONST` `&((BE *)0)->m` or array members.

**Tried.**
- `out/p11_const_init_self_addr.c` (and `out/p06_gaddrof_params.c`): `o0` — `&a[0]` in `a`'s initializer leaves `const_init_valid == 1` (`20` vs hosts `118`); `out/p09_gaddrof_cov.c` (`test_const_init_whole`) passes (`same`).
- `out/p18_vla_ternary.c` (and `out/p05_vla_decay.c`): `o0` — `c ? a : b` on VLAs goes via `gv()` (`load.c:573`) -> `gaddrof()` and returns slot addresses (`-2130706496 -2130706512` vs hosts `10 20`); `out/p12_vla_gv.c` (`(int *)a`, `a == b`, `c ? a : ext`) and `out/p10_vla_const_cond.c` (`0 ? a : b`) pass (`same`).
- `out/p09_gaddrof_cov.c` (`&p0`, `&p1`, `&p2`, `&p3`, `&p4`, far local, `sizeof`/`_Alignof` on `&x`) and `out/p17_nocode_goto.c` (`goto` into `if (0)` taking `&l`/`&p`) pass (`same`); 40/56 lines of `gaddrof` covered (unexecuted `144-174` is legacy `VT_LLOCAL`).

**Open.**
`VT_LLOCAL` branch (`load.c:142-175`) appears unreachable in IR mode (no frontend caller creates `VT_LLOCAL`). Interior `const_init` escape (`const-init-buffer-survives-interior-address-escape.md`) and `&a`/`cleanup` VLA (`vla-address-of-gives-slot-address.md`, `cleanup-of-vla-gets-slot-address.md`) remain open in `docs/bugs/`.

## `gv`

- hash: 617cc43056
- status: draft
- report: cond-complex-double-loses-imaginary-part.md, pragma-option-b-crashes-on-static-data.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites+reports

**Says.**  Turns vtop into a value held in a vreg (loading lvalues, constants, addresses and pending compares, and
extracting bitfields), or leaves it as it is when it already carries a vreg or register.

**Needs.**

1. An early return (valid vr, no VT_LVAL) only when the SValue really is that vreg, not a stale vr left on a constant or address.
2. A pending VT_CMP/VT_JMP/VT_JMPI becomes 0/1 before any use.
3. A byte-reversed lvalue (plain or bitfield storage unit) is swapped exactly once.
4. Bitfield extraction uses the field's position, width and signedness, and adjust_bf's forced VT_LVAL only meets a real lvalue.
5. The type left on vtop after extraction does not lose the field's promotion for later operators.
6. A float constant is placed in rodata with its own size and alignment.
7. An array lvalue yields its address, not element 0.
8. The vreg's width and class match the whole value (including _Complex, 8 or 16 bytes).
9. The LOAD keeps the access properties of the source (volatile, underaligned).
10. The return value means something to the caller.

**Checked by.**

1. 474-475 excludes lvalue, bitfield and compare only; for a stale vr on VT_CONST/VT_LOCAL: NOTHING.
2. 475, 617, 624 (vset_VT_JMP).
3. 481-485, 507-511, 237 (flag cleared before the recursive gv).
4. 496-534, adjust_bf; non-lvalue with auxtype != -1: NOTHING in gv (relies on bitfields always being lvalues here).
5. NOTHING in gv (relies on gen_op/combine_types promoting before the gv).
6. 539-553.
7. 568-572.
8. 601-609 handles float/double/long long only; _Complex: NOTHING (relies on callers not passing complex).
9. 627 copies the type; vtop itself is the LOAD source (629).
10. NOTHING: returns 0 or `vv`, never a register; arm-thumb-emit.c:999 uses it as one (VLA path, not checked whether live).

**Tried.**

- 1: constant folds `x*0`, `x&0`, `x|-1`, array/address ternaries and commas (ar.c): missed, only 6 lines of gv ran; proves nothing.
- 4: bitfields through `({})`, comma, `?:`, assignment, `+=`, struct return, packed and 60-bit fields (bf1.c, bf2.c): same.
- 4/5: statement-expression of a wide unsigned bitfield minus 100: gcc and clang disagree, so the lines were removed.
- 3: scalar_storage_order bitfields, packed and not, static init against run-time stores (sso2.c): same. clang ignores the attribute, so raw bytes were not compared with gcc.
- 8: _Complex float via `({})`, comma, varargs, volatile, `!`, return (cx4.c): same; _Complex int likewise (cx3.c): same.
- 8: _Complex int `?:` (cx2.c): o0, the known report (arms selected as scalars in cond.c).
- 8: cx1.c (_Complex float/int through `({})`, comma, `?:`, varargs, `!`, `&&`): o0, faults at `b = c?*q:vi` (_Complex int `?:`), the same known report cond-complex-double-loses-imaginary-part.md (verifier).
- 2, 6: compares stored to bitfields, nested `&&`/`?:`, float constants in `?:` (jm.c, misc1.c): same.
- -b bounds check (bc.c, line 556): judge "error": tcc itself segfaults because `#pragma comment(option, "-b")` turns bounds checking on without the `.bounds` section; new report pragma-option-b-crashes-on-static-data.md (verifier). Line 556 still never ran.

**Open.**
Lines 639-678 are dead (rc2 is always RC_INT at 574), as is the error at 643. Line 556 never produced a verdict.
Line 570-571 (array lvalue) never ran in any program. Whether alloca code at arm-thumb-emit.c:999 is reachable was not
checked. bc.c's crash is the pragma -b compiler segfault (not gv). The coverage evidence is moderate: no program reached more than 68 of 104 lines.

## `gv_dup`

- hash: f616304805
- status: draft
- report: complex-float-postincrement-value-as-address.md, lexpand-coalesce-destroys-shared-vreg.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Materializes `vtop` into a duplicate-safe value (or temp stack slot for `VT_VECTOR`, split pair via `lexpand`/`lbuild` for 32-bit `VT_LLONG`, extracted value for `VT_BITFIELD`, or `ASSIGN` into a fresh `VT_INT` temp) and duplicates it on the vstack.

**Needs.**
1. `vtop` is not a `_Complex` value (`VT_COMPLEX`), because `ASSIGN` with `sv.type.t = VT_INT` copies only the real part into a scalar temp while leaving `VT_COMPLEX` on `vtop`.
2. For `float`/`double` (`is_float`), the `ASSIGN` destination temp `sv` must receive the full floating width and FP vreg metadata (`is_float`/`is_double`) rather than staying a 32-bit `VT_INT`.
3. `ASSIGN` (`load.c:794`) and `lexpand`'s `ASSIGN` (`longlong.c:137`) must not coalesce away a vreg definition still referenced by another vstack entry.
4. `sv`'s uninitialized fields (`type.ref`, `pr0_reg`, `sym`, etc.) must not be read by `tcc_ir_put`.
5. `VT_LLONG` bitfields and 32-bit bitfields must be extracted before splitting/copying; `VT_VECTOR` must allocate a non-aliasing temp local slot.
6. Volatile lvalues must be read once and the duplicated rvalues must have `VT_LVAL` cleared so callers do not re-read memory.

**Checked by.**
1. NOTHING in `gv_dup` or `attribute.c:inc` (`complex-float-postincrement-value-as-address.md`).
2. `load.c:790` sets `sv.type.t = VT_INT`, and `ir/gen/put.c:291-292` overrides `dest->type = src1->type` and calls `tcc_ir_vreg_type_set_fp` (`put.c:309`) when `src1` is float/double.
3. NOTHING prevents `put.c:383` from coalescing `ASSIGN` when another vstack entry shares the source `TEMP` (`lexpand-coalesce-destroys-shared-vreg.md`, including its `cast.c:1223` -> `gv_dup` Second way).
4. `load.c:790-793` leaves `sv.type.ref` and metadata uninitialized (NOTHING initializes `sv`); `put.c:291` copies `src1->type` for floats, and `svalue_to_iroperand` ignores `type.ref` for `VT_INT`.
5. `load.c:764-768, 785-789` extract bitfields via `gv(RC_INT)`; `load.c:734-759` copies vectors via `get_temp_local_var` + `vstore`.
6. `load.c:794-796` reads `vtop` once into `sv` and sets `vtop->r = 0`; for `VT_LLONG`, `lexpand` loads `full` once.

**Tried.**
- `out/p03_gv_dup.c` (`int`, `unsigned`, `signed char`, `unsigned char`, `short`, `float`, `double`, `long long`, `unsigned long long`, `BF`, packed `PBF`, big-endian `BE` scalar/double/bitfield, Elvis `a ? : b`): `same`.
- `out/p08_gv_dup_bitint.c` (`_BitInt(5)`, `unsigned _BitInt(5)`, `_BitInt(12)`, `_BitInt(40)`, `unsigned _BitInt(40)`, `_Bool`, `volatile` `int`/`long long`/`double`): `same`.
- `out/p14_gv_dup_hardfloat.c` (`// float-abi: hard`, `float`/`double` `++` and `?:`, pointer `BF64` `->x++`/`->y++`): `same`; 32/47 lines covered (`737-758` `VT_VECTOR` unreached because clang rejects `v++` on vectors).

**Open.**
`VT_VECTOR` branch (`load.c:734-759`) was not executed under `judge` (clang rejects `v++` on vector types, and `?:` does not accept vectors). Uninitialized `sv.type.ref` at `load.c:790` relies on `svalue_to_iroperand` not reading `type.ref` for `VT_INT`.

## `pin_call_arg_temp_slot`

- hash: 5e7eeef8e4
- status: draft
- report: chk-call-saved-arg-temp-slot-reused.md, complex-llong-const-cast-temp-slot-not-held.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks in pending_call_temp_slots the temp slot an already-pushed call argument lives in, by its vreg or by its frame offset, so get_temp_local_var does not hand it out again before the call.

**Needs.**  1. every argument kept in a temp slot (vreg-tagged or offset-only) is pinned before the next argument is built
2. the offset match names only temp slots (a user local at the same offset cannot be wrongly pinned: harmless, over-pins)
3. pending_call_temp_slots is cleared/restored after the call

**Checked by.**  1. callers call.c:1743, 1766 (only sret/vfp-return pointers); other arguments: NOTHING here, the complex-argument cases are the open reports chk-call-saved-arg-temp-slot-reused.md and complex-llong-const-cast-temp-slot-not-held.md
2. load.c:51-53 (over-pinning only costs a slot)
3. call.c:3517-3553 saves/restores; clearing elsewhere not read

**Tried.**  1. complex long long constants in 3-argument calls (a3.c, c1.c, d1.c, e2.c): c1.c same; a3.c, d1.c, e2.c `o0`: a float-complex constant (`1.0f + 2.0fi`, `1+2*I`) converted to a `_Complex long long` argument reads packed double bits. That is the known complex-const-cast-to-integer-type-wrong.md (fault 2, cast.c:908 cplx_const_set packs doubles), not a temp-slot fault: one constant alone in a one-argument call is wrong too (verifier run), and an integer-complex constant `g(1 + 2i, 0)` is right.

**Open.**  where pending_call_temp_slots is cleared after a normal call was not read.

## `get_temp_local_var`

- hash: 1004c15353
- status: draft
- report: complex-llong-const-cast-temp-slot-not-held.md, cond-struct-array-member-temp-slot-reused.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a frame offset of a free temp slot of at least size/align (allocating a new one, up to 8), storing its vreg tag in *vr_out (-1 when the table is full), and kills vector recipes for it.

**Needs.**  1. a slot named by a vstack entry's vr or pinned in pending_call_temp_slots is not returned
2. the bit mask fits: 8 slots, VR_IS_TEMP_LOCAL covers -2..-9
3. a slot that a pushed value names only by offset (vr -1) is not returned
4. the new slot's size/align are those asked

**Checked by.**  1. load.c:63-74, 78
2. gen_priv.h:175 (8) with tcc.h:664 and `1 <<` of an int index below 8
3. NOTHING (entries with vr -1 are not seen): open reports complex-llong-const-cast-temp-slot-not-held.md, cond-struct-array-member-temp-slot-reused.md
4. load.c:78, 87-93

**Tried.**  3. complex (_Complex long long) calls and struct ?: arguments (a3.c): `o0` from the known complex-const-cast-to-integer-type-wrong.md (float-complex constant to `_Complex long long`), so the -O levels were not compared; b1.c, b2.c, c1.c, k2.c, s1.c same.

**Open.**  slot-table-full path (vr -1) not reached (97-98 never ran).

## `move_reg`

- hash: da01533675
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Does nothing (IR-only stub).

**Needs.**  none beyond the types

**Checked by.**  none: never changes state.

**Tried.**  m1.c (verifier): reached only without IR (`tcc_state->ir` NULL, cond.c:390), a `?:` in a file-scope sizeof; judge same.

**Open.**  nothing

## `pop_local_syms`

- hash: c5fe1cc140
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers debug info for the local scope if debugging is on, then sym_pop's down to b.

**Needs.**  local_stack/b consistent

**Checked by.**  callers pass NULL or a saved stack mark (regalloc.c:1407).

**Tried.**  none

**Open.**  nothing

## `incr_offset`

- hash: 82a45d500f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Advances the lvalue on vtop by offset bytes (address + offset, lvalue again, same type).

**Needs.**  1. vtop is an lvalue
2. the address add keeps the underaligned/packed mark (gen_op does)

**Checked by.**  1. callers complex.c:127,140, incr_bf_adr; gaddrof for VT_LLOCAL handled
2. op.c gen_op wrapper

**Tried.**  complex and packed-bitfield programs (a1.c, f2.c, b1.c): same as hosts.

**Open.**  nothing

## `incr_bf_adr`

- hash: 67871165a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Retypes vtop to an unsigned byte and advances the lvalue by o bytes.

**Needs.**  vtop an lvalue

**Checked by.**  trivial wrapper of incr_offset.

**Tried.**  none

**Open.**  nothing

## `load_packed_bf`

- hash: ca57d7553f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads a bitfield through single-byte loads, ORs the pieces and sign-extends for signed types.

**Needs.**  1. vtop is the byte lvalue base
2. bit_size >= 1, pieces <= 8 bits each, shifts < type width
3. signed result extended from `bits` = bit_size
4. the base lvalue is duplicated, not re-evaluated (vdup of a side-effect-free address)

**Checked by.**  1. adjust_bf returned VT_STRUCT (load.c:518)
2. loop load.c:269-287; n=min(8-bit_pos,bit_size)
3. load.c:289-294 (n = width - bits)
4. load.c:273 vdup

**Tried.**  37-bit llong, 13-bit signed, 5-bit and 3/7/9-bit packed fields (a1.c, f2.c): all lines ran, same as hosts.

**Open.**  bit_size 64 (shift by 64) cannot occur: bit_size <= base width and a full-width unit goes the aligned path (not exhaustively checked).

## `store_packed_bf`

- hash: 4aa29be9d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores vtop into a bitfield byte by byte, merging with the old bytes under a mask; value of the assignment left to the caller.

**Needs.**  1. source evaluated once (gv_dup for non-const)
2. mask m for the piece, with 0x80 case handled
3. shifts `bits`, `bit_pos` within the width
4. source narrower than 8*pieces bits: high bits masked off

**Checked by.**  1. load.c:301, 308
2. load.c:319-322
3. load.c:310-313
4. load.c:317-320 masks only when n<8; whole bytes (n==8, bit_pos==0) rely on the byte store truncating

**Tried.**  packed 5/13/37/3-bit fields, ++, -=, ^=, and a[i] arrays (a1.c, f2.c): same as hosts; assignment-as-value (t4) also right.

**Open.**  vstore.c's caller side (the result value) not read.

## `adjust_bf`

- hash: 647ff322cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If the bitfield's Sym names an access type (auxtype), retypes vtop to it and marks it an lvalue; returns auxtype (-1 / VT_STRUCT for byte mode).

**Needs.**  1. type.ref is the field Sym of the bitfield
2. the narrowed access type covers the whole bitfield
3. alignment of the narrowed access (packed) is handled by the caller

**Checked by.**  1. load.c:336 (0 return)
2. struct layout (auxtype computed at layout, not read)
3. underaligned marks elsewhere

**Tried.**  packed programs a1.c, f2.c: same as hosts.

**Open.**  layout code that sets auxtype not read.

## `sso_scalar_size`

- hash: 70f3c43583
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte size of a byte-swappable scalar (array element), 0 for anything else.

**Needs.**  none beyond the types

**Checked by.**  '0' is the safe answer; callers treat it as not reversed (unary.c:1008 would then not swap: sizes of char/bool/enum are 0 by design).

**Tried.**  none

**Open.**  nothing

## `sso_uint_type`

- hash: cd72f873a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unsigned integer CType of 2/4/8 bytes.

**Needs.**  size in {2,4,8}

**Checked by.**  sso_scalar_size only returns those (VT_LDOUBLE is 8 on ARM).

**Tried.**  none

**Open.**  nothing

## `gen_reinterpret`

- hash: 7d730997fe
- status: draft
- report: sso-store-result-value-lost.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores vtop into a temp slot as its own type and re-reads the slot as `to` (same size): a float<->integer bit cast.

**Needs.**  1. `to` and the source type have the same size
2. the slot is not reused before the re-read (vr tag set on both pushes)
3. no copy of the source value still on the vstack depends on the store being kept separate: vstore folds the producing instruction into the slot

**Checked by.**  1. callers: sso_load_reversed (size from sso_scalar_size), sso_store_reversed
2. load.c:392, 397 set vr
3. NOTHING: sso_store_reversed keeps a vdup'd copy (line 446)

**Tried.**  sso_store_value_lost.c, g1.c, h1.c, f1.c (chain() line): the kept copy is undefined at every level (new report). Loads (k2.c) are right.

**Open.**  vr == -1 (slot table full) case not run.

## `sso_load_reversed`

- hash: 30c87902db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Loads the byte-reversed lvalue as an unsigned integer, swaps the bytes and converts to the member's type (through a slot for floats).

**Needs.**  1. type is a scalar of size 2/4/8 (else tcc_error)
2. volatile kept on the load
3. float result bit-cast, not value-converted
4. sso_reversed cleared so the recursion in gv terminates

**Checked by.**  1. load.c:405-408
2. load.c:410
3. load.c:415-416
4. load.c:406

**Tried.**  k2.c (float/double loads in call arguments and loops), s1.c: same. f1.c is `o0` only on its chain() line (the store-value bug, sso-store-result-value-lost.md); its loads print what the hosts print.

**Open.**  line 408 and 418 never ran; the one-slot reuse across two loads in one expression (k2.c f3 args) was right.

## `sso_load_operand`

- hash: 555f434e2e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a copy of sv, gv()s it (loading and swapping) and returns the value in *out, leaving the caller's SValue alone.

**Needs.**  sv a reversed lvalue

**Checked by.**  put.c:81-85 calls it only for LVAL && sso_reversed.

**Tried.**  s1.c (verifier): a returned value, a condition and variadic printf arguments read from big-endian members, 6 of 6 lines; judge same.

**Open.**  nothing

## `sso_store_reversed`

- hash: 5141af5ffc
- status: draft
- report: sso-store-result-value-lost.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Converts the source to the member's type, byte-swaps it and stores it as the unsigned integer; the converted source stays as the value of the assignment.

**Needs.**  1. destination is a scalar of size 2/4/8
2. the value kept for the result stays valid after the swapped copy is stored
3. volatile on the store only
4. source evaluated once

**Checked by.**  1. load.c:438-441
2. NOTHING (vdup at line 446 gives two entries on one vreg; float path reinterprets the copy through a slot and vstore retargets the producer)
3. load.c:443, 451
4. load.c:445 gv, 446 vdup

**Tried.**  Float and double members, value used: wrong at -O0 (new bug). Integer members (c5, p6) fine.

**Open.**  line 441 never ran; bitfield sso stores not tried.
