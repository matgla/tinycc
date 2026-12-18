# source/backend/generators/function.c

## `gen_function_body`

- hash: a302eb07ea
- status: draft
- report: select-equal-slot-arms-drops-second-it-load.md, vla-pointer-param-row-size-slot-never-written.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10; updated by Antigravity, 2026-12-18
- kind: rewrites

**Says.**  Compiles one parsed function: runs the IR passes, regalloc and codegen, then publishes inlining class, purity, constant-result and zero-extension facts about it, folds identical bodies (ICF), patches label differences, and tears down per-function state.

**Needs.**
1. Per-function state (flags, label stack, fixups, nested funcs, depth) is reset at entry and restored at exit, also on the error path.
2. Nested-function captured vregs lose `addrtaken` only when no chain op, no trampoline, and no real call/sibling/escape can reach them (1162-1277).
3. Inline classes (auto_inline, small_leaf, wrapper) are set only for bodies safe to replay (no alloca, static chain, volatile params, etc.) and only when the body is final (not weak).
4. ICF folds only bodies whose address identity/relocations/attributes are indistinguishable.
5. `func_ret_zext` published reflects what every return really holds, narrowed on recompile.
6. Label-difference fixups use final symbol values and the right width.
7. Pass order is sound: purity/const-result caches are taken from the final IR.
8. The text it emits (codegen) is correct for the IR.

**Checked by.**
1. 1862-1891 reset/restore; error path via gen_function_errored_end (1153).
2. 1174, 1195-1201 (nb_real_calls), 1222-1242; partially: sibling check scans tokens only.
3. 1441 body_is_final, 1494-1496, 1523-1525, 1531-1533 (nested, copier); alloca replay is an open report.
4. tcc_icf_try_fold (other file); 1802. Alias case is an open report.
5. 1813-1815.
6. 1819-1843 (read at function end; all symbols defined by then).
7. NOTHING (not examined deeply: 1449-1478).
8. tcc_ir_codegen_generate: NOT guarded here; c4-c8 hit the open select-equal-slot-arms-drops-second-it-load.md (-O0, `load_full_const` imm_cache records the `ldrne` of an ITE as unconditional).

**Tried.**  
- 1: nothing broke in the nested-function programs out/a3.c, a5.c (captures, address-taken, function-pointer use; -O0..-O2 agree). a5.c is `o0` only against its own wrong `// expect` lines: gcc prints `3106 74 13`, as tcc does at every level.
- 3: static locals, return/frame address, setjmp, varargs, label address, volatile, asm memory, struct returns inlined (b1-b4): same.
- 4: identical static/extern functions with address compare, tables, sections, aligned, constructors (c1-c4): c1, c3 same; c4 o0 (the IT-load bug of need 8, not ICF: `w1 == w2` stays 0). c2 was unclean (hosts disagree on aligned/section).
- 5: narrow-returning functions called with wide inputs (a4, c3): same.
- 6: label-address differences in static tables (a2): same, but widths 1, 2, 8 and the fixup path (1823-1840) did not run.
- Bug seen in codegen at -O0: out/c4.c-c8.c (function addresses selected by `?:` then compared), the open select-equal-slot-arms-drops-second-it-load.md (its symbol-address case).
- The earlier card's vla-pointer-param-row-size-slot-never-written.md still reproduces (its r2_4.c program: hosts `180 12024`, tcc -O0 `1971210 2004`).

**Open.**  Weak: ran 250-350 of 514 lines. Never reached: 1163-1278 (nested addrtaken clearing with no chain op), 1299-1304 (vfp ret), 1461-1478 (const/switch snapshots), 1574-1585, 1685-1696, 1707-1714, 1761-1768, 1823-1840 (label diff fixups), -fstack-usage paths, IR-body, instrument-functions, -b. Not reviewed deeply: the inline heuristics 1494-1752.

## `funcname_of`
- hash: 1ec177c448
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The name a function is compiled under: the token's string, or a private copy of a temporary name.
**Needs.**  none beyond the types.
**Checked by.**  line 62 (only names whose `str` has the temporary mark are copied, line 64).
**Tried.**  nothing: every program runs it on `main`.
**Open.**  The copies live until `gen_function_depth` drops to 0 (`funcname_copies_free`); an error path that leaves the depth
raised keeps them until the state is freed.

## `funcname_copies_free`
- hash: 3f93ec8e79
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Releases the name copies; the array is reset to empty.
**Needs.**  none beyond the types.
**Checked by.**  callers at lines 800 and 947 free only when `--gen_function_depth` reaches 0.
**Tried.**  nothing.
**Open.**  nothing.

## `ir_operand_is_memory`
- hash: 084d24d8ab
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Whether an operand names real memory (symbol, stack slot, dereference, address-of) rather than a register-resident scalar.
**Needs.**
1. A SYMREF operand is memory, lvalue or address-of (line 106-107).
2. An lvalue that is not a local VAR vreg is memory (line 110-111).
3. `is_local && !is_lval` is an address, hence memory (line 112).
4. A local VAR lvalue is register-resident only while nothing else can name its slot: not volatile, address not taken.
**Checked by.**
1. line 106-107
2. line 110-111
3. line 112
4. NOTHING (the address-taken and volatile cases are left to the operand builders and to `lcs_span_has_memory`,
   loop_const_sim.c:45, which adds the volatile test and the MLA accumulator).
**Tried.**  `cal1.c`: helper with a loop over a global-free `int` (register-only), one with a `volatile` loop counter, one with a
pointer walk, one with a 64-bit accumulator; all called with constant arguments. Same.
**Open.**  MLA's accumulator operand is not examined here, `lcs_span_has_memory` examines it; sound only because the second test
runs on every candidate span. The predicate and the rewrite do not agree on what they count; harmless today.

## `ir_body_is_register_only`
- hash: 33cfdf71d3
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Whether the optimized body has no memory operand at all; when yes and it has a loop, the tokens are kept so that
`ssa:loop_const_sim` may collapse the loop at a constant-argument call site (`func_const_arg_loop`, line 1673-1674).
**Needs.**
1. Indexed, post-increment and block-copy ops are memory even with vreg operands (line 124-127).
2. Every dest, src1 and src2 of every other op is not memory (line 128-133).
3. The fact about the definition's IR still holds for the body replayed in the caller.
**Checked by.**
1. line 124-127
2. line 128-133 (via `ir_operand_is_memory`)
3. NOTHING: the caller replays the tokens; what was a `V` operand in the definition is a fresh local in the caller, and
   `lcs_span_has_memory` re-checks every span before folding.
**Tried.**  `cal1.c` (see above), `pred1.c` (static predicates with loops over parameters). Same at -O1, -O2, -Os.
**Open.**  Needs 3 is guaranteed only by the second check in `loop_const_sim.c`; a caller of `lcs_fold_region` without it would
expose it. Not looked for.

## `ir_call_is_barrier`
- hash: d28493bae2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Whether a call quad is one the backend emits as an instruction (`__tcc_dmb`, `__tcc_ax_*`, `__tcc_mc_*`), so that it
does not make the body a non-leaf.
**Needs.**
1. Only a direct FUNCCALLVOID to `__tcc_dmb` counts, or a direct call to a name `tcc_is_inline_machine_call` accepts (line 165, 172).
2. The callee named is the compiler's own, not a user function of the same name.
**Checked by.**
1. line 165-172
2. NOTHING (reserved identifiers; a program that defines `__tcc_dmb` has undefined behaviour).
**Tried.**  nothing (a valid program cannot define these names).
**Open.**  A FUNCCALLVAL to `__tcc_dmb` returns 0 (line 172); whether the backend emits that one too was not looked at.

## `ir_body_is_acyclic_wrapper`
- hash: ac7daa9b79
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The body has one to `maxcalls` real calls, no asm, apply, indirect jump or VLA, and the CFG has no cycle.
**Needs.**
1. The four op kinds make it false (line 182-184).
2. Barrier calls are not counted (line 185, `ir_call_is_barrier`).
3. `tcc_ir_cfg_has_cycle` sees every back edge.
**Checked by.**
1. line 182-184
2. line 185
3. NOTHING here: left to `tcc_ir_cfg_has_cycle` (the entry of a block by `goto *p` is not a cycle, a loop through one is).
**Tried.**  `cal1.c`: `w` (a wrapper of a leaf) and `w2` (wrapper of a wrapper), each called with a constant. Same.
**Open.**  nothing.

## `ir_body_is_leaf`
- hash: cd4be5d158
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The body has no call, asm, apply, indirect jump or VLA.
**Needs.**
1. The six op kinds make it false (line 199-200); a barrier call is skipped first (line 197).
**Checked by.**  line 197-200 (`ir_call_is_barrier` for the skip).
**Tried.**  `pred1.c` (predicates without calls), `cal1.c` (`leaf`). Same.
**Open.**  A leaf may still read and write memory; `ir_body_is_acyclic_leaf` does not say otherwise.

## `ir_body_is_acyclic_leaf`
- hash: a309ecd4be
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Leaf and cycle-free.
**Needs.**  1. both facts hold. **Checked by.**  line 208 (`ir_body_is_leaf`, `tcc_ir_cfg_has_cycle`).
**Tried.**  `cal1.c`, `pred1.c`. Same. **Open.**  nothing.

## `ir_operand_is_reg_value`
- hash: 7c1b043a99
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The operand is a vreg read as is, or a VAR read through its spill slot.
**Needs.**  1. not a symbol, not NONE, vreg >= 0 (line 215); 2. VREG tag: not an lvalue (line 217-218); 3. STACKOFF tag:
lvalue, local, VAR type (line 219-220). **Checked by.**  line 215, 217-218, 219-220.
**Tried.**  nothing (a size estimate input; no program was aimed at it).
**Open.**  A volatile VAR read through its spill slot answers yes; only the size estimate reads it.

## `ir_operand_deref_vreg`
- hash: 5645e907cb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The vreg an lvalue VREG operand reads or writes through, else -1.
**Needs.**  none beyond the types. **Checked by.**  line 227.
**Tried.**  nothing. **Open.**  nothing.

## `ir_operand_is_arg_read`
- hash: d0a4ae34f6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  A load from the home of an incoming parameter (stack-passed or address-taken).
**Needs.**  1. STACKOFF, lvalue, local, not NONE (line 237); 2. PARAM vreg type, or no vreg and `is_param` (line 238).
**Checked by.**  line 237, 238. **Tried.**  nothing. **Open.**  nothing.

## `ir_operand_is_arg_addr`
- hash: 8a8c765dd9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The address of an incoming parameter's storage: the same test as `ir_operand_is_arg_read` with `is_lval` clear.
**Needs.**  1. STACKOFF, not lvalue, local, not NONE (line 245); 2. PARAM type or `is_param` (line 246).
**Checked by.**  line 245, 246. **Tried.**  nothing. **Open.**  The two must stay complementary: both in one function would be safer.

## `ir_operand_is_frame_slot`
- hash: ca43dfe5c4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  A stack slot without a vreg (`vreg_type == 0`) and the asked lval flag.
**Needs.**  none beyond the types. **Checked by.**  line 251-252. **Tried.**  nothing. **Open.**  nothing.

## `ir_operand_is_undefined_fill`
- hash: d55770e100
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The INT32 immediate 0xaaaaaaaa (Zig's `undefined`).
**Needs.**  1. plain immediate, not a symbol, INT32, that value. **Checked by.**  line 258-259.
**Tried.**  nothing (C cannot produce it). **Open.**  nothing.

## `ir_marshal_index`
- hash: 76b27dc273
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The index of vreg `vr` in the marshalling array, or -1 when out of range.
**Needs.**  1. TEMP, VAR, PARAM positions map to [0, temps), [temps, temps+locals), [.., +params) (line 270-278); 2. bound
`b < n` (line 280). **Checked by.**  line 270-278; line 280.
**Tried.**  nothing (size estimate). **Open.**  An unknown vreg type gives b = -1: safe.

## `ir_marshal_def`
- hash: afa15e29e2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The marshalling class a defining op gives its destination (copy, constant offset, address of a parameter, sret reload).
**Needs.**
1. Only ASSIGN, LOAD, LEA, ADD define a class (line 288).
2. ADD: the class of src1, provided src2 is a plain immediate (line 292-297).
3. `&param` gives ARG (line 298).
4. A LOAD of the frame slot at `func_vc` under sret gives SRET (line 300).
5. Otherwise the class of src1's vreg (line 302).
**Checked by.**  line 288; line 292-297; line 298; line 300 (`func_vc` from the caller); line 302.
**Tried.**  nothing (size estimate: a wrong class changes whether a helper is inlined, not what it computes).
**Open.**  Needs 4: `ir_operand_is_frame_slot(s, 1)` does not check that the slot is the sret home rather than a local at the
same offset; `func_vc` is the only guard.

## `ir_split_param_copy_ops`
- hash: 839f717867
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Counts the prologue ops that copy a struct parameter split between registers and stack into its home, so the size
classes leave them out.
**Needs.**
1. Only bodies with parameter forms (line 316).
2. Loads: STACKOFF, no vreg, lvalue, `is_param` set, offset inside a HOME form's stack words, value a plain vreg (line 327-339).
3. Stores: into the HOME form's range, value a PARAM vreg or one of the loaded vregs (line 346-353).
4. At most 64 loaded vregs (line 339).
**Checked by.**  line 316; line 327, 339; line 346-352; line 339 (`nloaded < 64`).
**Tried.**  nothing (size estimate). **Open.**  nothing.

## `ir_copy_is_free`
- hash: c1a2c109ba
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  An ASSIGN between two vregs the allocator gave the same register(s) emits nothing.
**Needs.**  1. both plain VREG operands, same type and signedness, neither local (line 474-476); 2. neither spilled, dest has a
register (line 479-480); 3. same register in r0, and in r1 for a pair (line 482).
**Checked by.**  line 474-476; line 479-480; line 482.
**Tried.**  `pred1.c` (`return true;`/`return false;` copies). Same. **Open.**  Runs after the allocator; a later pass that
moves registers would void Needs 3. Not looked at.

## `ir_temp_is_bool_const`
- hash: 57904ae287
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  TEMP `vr` is 0 or 1 at every read: each definition copies 0, 1 or another such TEMP.
**Needs.**
1. `vr` is a TEMP, recursion bounded (line 490).
2. Every op defining `vr` is an ASSIGN to a non-lvalue destination (line 498).
3. Its source is the immediate 0 or 1, or a VREG that is another such TEMP (line 501-508).
4. There is at least one definition (line 511).
**Checked by.**  line 490; line 498; line 501-508; line 511.
**Tried.**  `pred1.c`: `_Bool` and `unsigned char` predicates whose result comes from a comparison, from a negated `unsigned
char` in a loop, and from a chain of two copies; callers compare with 1 and add. Same.
**Open.**  A definition by an op with `has_dest` clear, or of the high word of a pair, is not seen; then `defs` stays 0 or the
temp is accepted on its low definitions only. No such op found; not checked further.

## `ir_body_is_small_predicate`
- hash: 917827e3df
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  A static `_Bool`/`unsigned char` function of at most 32 emitting ops whose every return is a constant 0/1 or a
bool-constant temp: it may be inlined as a small leaf although it has a loop.
**Needs.**
1. -O2 or more, not -Os, pass on, static, bool or unsigned byte return (line 522-524).
2. The function is at least pure (line 525).
3. Every RETURNVALUE returns 0, 1 or a bool-const temp (line 534-541); at least one return (line 544).
4. Op count after leaving out the copies `ir_copy_is_free` drops and the split-parameter copies (line 530, 544).
**Checked by.**  line 522-524; line 525; line 534-541 and line 544; line 530 and line 544.
**Tried.**  `pred1.c` (four predicates with loops and branches, results used as `== 1` and in arithmetic). Same.
**Open.**  A `void` return falls off the end: `returns > 0` refuses. A return of a value that is 0/1 only by the body's logic
(not by construction) is refused: conservative.

## `ir_body_backedges`
- hash: 831bec46a9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Number of JUMP/JUMPIF quads whose target index is not after them.
**Needs.**  1. the target is an instruction index comparable with `i` (`tcc_ir_op_dest_imm`). **Checked by.**  line 555-556.
**Tried.**  nothing (a bound on how often a helper is expanded). **Open.**  Only JUMP/JUMPIF are counted: a back edge of an `IJUMP` (computed `goto`) is not seen, so a loop entered that way
counts as zero. It is a bound on expansion, and `ir_body_is_leaf` refuses an IJUMP body first.

## `ir_body_wraps_small_leaf`
- hash: 3cfd140a26
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  A wrapper measured after its one small leaf was expanded into it keeps the wrapper class when its own ops are
wrapper-sized and it adds no more back edges than the leaf's bound.
**Needs.**  1. passes on, exactly one leaf site (line 570-571); 2. size bounds (line 572-573); 3. back edges within the bound
(line 575). **Checked by.**  line 570-571; line 572-573; line 575.
**Tried.**  `cal1.c`: `w2` (wrapper of a wrapper of a leaf). Same. **Open.**  `inline_leaf_ops`, `inline_leaf_sites`,
`inline_leaf_backedges` are the caller's bookkeeping; whether they describe the leaf just expanded was not looked at.

## `ir_body_is_small_loop_leaf`
- hash: e736908a19
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  A static leaf with a loop may be inlined as a small leaf when it is small, or a small predicate, or wraps a small
leaf, and its token body has no unsafe loops.
**Needs.**
1. pass on, static (line 582-583);
2. size: one of the three classes (line 584-585);
3. leaf with a cycle (line 586);
4. the function's tokens are kept and `inline_body_has_unsafe_loops` says no (line 589-592).
**Checked by.**  line 582-583; line 584-585; line 586; line 589-592.
**Tried.**  `pred1.c`, `cal1.c`. Same.
**Open.**  Needs 4 is left entirely to `inline_body_has_unsafe_loops` (another file): a loop in expression context (GNU
statement expressions, `goto` into a loop) that is fine in the definition is what it must refuse.

## `knr_arrival_type`
- hash: c7fc780599
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  The type an old-style parameter arrives in (integer promotion, float to double; or the prototype's type when one
is in scope), or 0 when it arrives as declared.
**Needs.**
1. Arrays, VLAs, vectors, complexes are never converted (line 622-623).
2. With a prototype: both declared and prototype types are arithmetic scalars (line 627-628), the prototype's is not an
   aggregate (line 629), and the two differ in type or signedness (line 630).
3. The arrival type is then the prototype's type without qualifiers and without `ref` (line 632-633).
4. Without a prototype: `char`, `short`, `bool` arrive as `int`; `float` as `double`; nothing else converts (line 636-641).
**Checked by.**  line 622-623; line 627-630; line 632-633; line 636-641.
**Tried.**  `knr1.c` (no prototype: signed char, short, float, unsigned char, unsigned short, const, unused parameter),
`knr2.c` (prototypes in scope for the same, plus `_Bool` and `int` for a `signed char` parameter), `knr9.c` (enum parameter,
VLA parameter with a converted size, `float` parameter whose address escapes), `knr10.c` (inlined old-style helpers in a loop
with values that need truncation). Same.
**Open.**  `arith = VT_BTYPE | VT_UNSIGNED` (line 620): a prototype parameter `long` against a declared `int` is accepted when
`VT_LONG` is a flag outside these bits on this target (both 32 bits: same passing, harmless) – not checked.

## `knr_params_arrive`
- hash: bcb5f835c5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites
**Says.**  Before the parameters are added to the IR: each old-style parameter that arrives converted gets the arrival type
and a fresh anonymous name; the originals are saved in the returned array.
**Needs.**
1. Only `FUNC_OLD` definitions with at least one parameter (line 655).
2. The prototype's parameters are paired with the definition's by position (line 658, 661).
3. Every converted parameter keeps its original type and name in `conv`, and gets a name no other symbol has (line 668-670).
4. `*pn` is 0 when nothing converts (line 654, 673).
**Checked by.**  line 655; line 658 and 661 (a prototype with fewer parameters, a constraint violation, ends the pairing at
NULL); line 668-670 (`anon_sym++`); line 654, 673.
**Tried.**  `knr1.c`, `knr2.c`, `knr4.c` (through a function pointer with a prototype; recursion through an old-style
definition), `knr9.c`, `knr10.c` (helpers later inlined). Same, except the known bug met in `knr4.c` (see below).
**Open.**  The arrival type replaces `p->type` (line 669) before `check_shadow_params` and `unused_params_begin` run: they see
the anonymous name, not the declared one. No program aimed at that.

## `knr_params_receive`
- hash: 72bcdbf2dd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites
**Says.**  After the parameters are added: restores each converted parameter's declared type and name, allocates its local,
and stores the arrived value into it converted to the declared type.
**Needs.**
1. Restore type and name before the body is parsed (line 685-686).
2. The arrived parameter is found under its anonymous name (line 684); when it is not found nothing is bound (line 687).
3. The local has the declared type, with `volatile` put back (line 689-692), and its own slot (line 693-695).
4. The store converts arrival type to declared type (line 699-703), without a conversion warning.
5. Runs after `tcc_ir_params_add` and before the body (gen_function_body line 1091-1092, gen_function_check_only_1 1948-1953).
**Checked by.**  line 685-686; line 684 and 687; line 689-695; line 699-703; callers.
**Tried.**  `knr1.c`, `knr2.c`, `knr3.c` (address-taken `float` parameter written through `&x` and read back; `signed char`
parameter written through a pointer; pointer and `long long` parameters beside converted ones), `knr8.c` (pointer write through a
parameter beside a converted `signed char` and a `volatile int`; second function writes through `&s`, `&u` of narrow
parameters), `knr9.c`, `knr10.c`. Same.
**Known bug met, not new:** `knr4.c`, `knr6.c` and `knr7.c` (`knr7.c` without any old-style definition) print a stale
parameter after `*(&s) = s * 2` for a `short`/`unsigned short` parameter at -O1/-O2/-Os; `irexec` names `ssa:cprop`. Same fault
as `cprop-load-redundant-over-store-through-param-address.md` (`cprop_load_redundant` in source/opt/ssa/scalar/cprop.c):
the K&R rewrite is not involved, `knr7.c` shows it on an ordinary definition. The name is on no `- report:` line here:
the fault is in cprop.c, not in this group.
**Open.**  Needs 2: when `sym_find2` fails for a parameter the body does use, the declared name has no storage: no program
was found that makes it fail (an unused parameter is simply not read).

## `gen_function_body_cb`
- hash: 61589224c5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  `recover_call`'s callback: compile the body of `sym`.
**Needs.**  none beyond the types. **Checked by.**  line 846. **Tried.**  nothing. **Open.**  nothing.

## `gen_function_check_only_cb`
- hash: 66382ac83e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  `recover_call`'s callback: the check-only parse of `sym`.
**Needs.**  none beyond the types. **Checked by.**  line 851. **Tried.**  nothing. **Open.**  nothing.

## `gen_function_recovering`
- hash: 93b714d3fb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Runs the body (or the check-only parse) under the recover machinery, saving the parser state that an error
outside the body's parse leaves changed, and restoring it through `gen_function_recovered`.
**Needs.**
1. Every field of the state an error can change is saved (line 863-869).
2. `func_recover` is reset to this frame before `gen_function_recovered` (line 873) and to the outer one after (line 876).
**Checked by.**  line 863-869 (NOTHING for "every": the list is by hand); line 873; line 876.
**Tried.**  nothing: it needs a program with an error, which the judge rejects.
**Open.**  Error paths only; not attacked. `gen_function_recovered` (line 900 on) was not reviewed.

## `gen_function`
- hash: 68a0c2d4b4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
**Says.**  Entry of the backend per function: under `-fsyntax-only` the check-only parse and the `func_compiled` mark; else
the body between two allocation-trace marks and inside the parse-diagnostic scope.
**Needs.**
1. `-fsyntax-only` without `check_only` already set takes the check-only path and returns (line 885-892).
2. `tcc_diag_parse_enter` is left on every path (line 894-896).
**Checked by.**  line 885-892; line 894-896 (`gen_function_recovering` does not longjmp out: `recover_call` catches).
**Tried.**  nothing. **Open.**  A diagnostic that stops the compile inside the body (`diag_stop`) skips line 896's leave on
purpose? Not looked at.

## `ir_body_inline_ops`

- hash: a8a474915c
- status: draft
- report: param-home-fwd-ignores-derived-pointer-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Returns the op count the inline size classes use: non-NOP ops less a split parameter's home copy, and, outside
-Os, less the marshalling ops. It does not change the IR (the skeleton's "rewrites" is only through inlining decisions).

**Needs.**
1. The result only steers a size choice: no caller treats a small count as proof that expansion is safe.
2. `m[]` is never indexed out of bounds, including for operands with no vreg.
3. The class fixpoint terminates.
4. `m[]` is freed on every path that allocates it.
5. A count that is zero or negative does not break a caller's arithmetic.
6. `func_vc` and `ir->vfp_ret_words` belong to the function whose IR is counted.
7. (Cost accuracy, not correctness) PARAM 0 is the hidden result pointer when `sret`.
8. (Cost accuracy) A discounted op really disappears on expansion (volatile accesses and writes through an
   out-pointer do not).

**Checked by.**
1. function.c:1505, 1527, 1552, 1557 each also call a shape test (acyclic leaf or wrapper); 1576, 1664 and 1687 add
   loop, token or leaf tests. 1528/1563 go through `ir_body_is_small_loop_leaf` (not read). Whether those tests are
   sufficient was not reviewed.
2. function.c:280 (range), 388-389, 402, 430, 445 (`b >= 0`).
3. function.c:402 (bits are only added).
4. function.c:458; the early return at 381 comes before the allocation.
5. function.c:1687 and 1748 clamp to 1; 573 and the `<=` tests accept any value.
6. NOTHING in this function; the caller runs while that function is being compiled (not traced further).
7. NOTHING (not verified against params.c).
8. NOTHING: lines 431-450 have no volatile test.

**Tried.**
- 6-8, a.c: 32-byte struct returns and arguments, `g = rev(g)`, `*x = rd(x)`, callee writing a global it was passed: same.
- 7-8, c.c: split struct parameter, 0xaa fills in a null optional: same.
- 8, e.c: reads through a volatile pointer, in-place reversal through two aliasing pointers: same.
- b.c: out-pointer first parameter, `a = pick(b, a, c)`: output matched, IR check flagged `self` (the known report).
- d.c, f.c: hit at -O1/-O2/-Os, `&a.v[1]` of a by-value struct written, then read. The IR after param_home_fwd is
  `Addr[StackLoc[-24]] ADD #4`, a store through it, and the home at -20 forwarded: the open report, not this function.

**Open.**
- Weak evidence for 6-8: a wrong count changes only which bodies are expanded, so "same" says little about the count.
  Counts and inlining decisions were not inspected.
- Lines 449-450 never ran.
- With `TCC_DISABLE_PASS=param_home_fwd`, d.c printed no output difference, but the IR check flagged `sret_nrvo` in
  `self2` (input 5, "memory differs at event 0"). Not investigated; may be a checker artefact or a latent fault.
- `ir_split_param_copy_ops` was read for its use here only; its 64-entry `loaded` cap affects the count alone.

## `gen_function_check_only_1`

- hash: b5d4160815
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Parses a function body for its diagnostics and flow checks into a throw-away IR, leaving the object file and the compiler's state as if the body had not been parsed.

**Needs.**
1. No symbol, relocation or data of the body reaches the object.
2. A block-scope redeclaration in the body does not change a file-scope symbol of the object in a way the source does not ask for.
3. The parse's IR is not seen by any later compile, and is freed.
4. Parameters, locals, cleanups, labels, label-difference fixups and nested functions of the body are all removed.
5. Flags or lists the parse adds to shared Syms (address taken, r0/r1 adapters, used) do not change what the later end-of-unit steps emit.
6. On a path that writes an object, no later codegen depends on state left here (ind, cur_text_section, nocode_wanted, loc).
7. check_only, gen_function_depth, recover and the diag parse id are restored, also on error.
8. A body with an error is never inlined later.
9. VLA parameter expressions are consumed or freed.

**Checked by.**
1. 1925, 1930; elfsym.c: put_extern_sym, greloca; vstack.c: get_sym_ref.
2. NOTHING (elfsym.c: update_storage has no check_only test).
3. 1945-1946, 2024-2025.
4. 1988-1989, 1995-2008.
5. NOTHING here. For adapters, elfsym.c: gfunc_regpair_emit_adapters skips one with no ELF symbol and not used.
6. state.c: check_dropped_statics and check_uncompiled_inline_functions run after the bodies are generated; 2010, 2014-2020. `loc` is not restored: NOTHING.
7. 2018, 2027-2030; function.c: gen_function_recovered.
8. 1980-1985.
9. 1966 (func_vla_arg frees), 1990.

**Tried.**
2. Block-scope extern with visibility, plain redeclaration of a weak function, weak object, incomplete array, in dropped statics (a.c, c.c, g.c): same.
5. Address of a static function in a dropped static's initializer, address of a global in static locals (a.c, c.c, e.c): same. No r0/r1 aggregate-returning function was tried.
- out/f.c (`__attribute__((cleanup))` on the returned local): `o0` (hosts 5, tcc -O0/-O1 6), the known cleanup-attribute-runs-before-return-value-is-read.md; not this function's fault.
6. Dropped and fully inlined statics with static locals, string and compound literals, label tables, asm goto, switch tables, K&R parameters, TLS, varargs, noreturn (a.c, b.c, d.c, e.c, g.c): same.

**Open.**  Weak: a "same" here only shows nothing leaked into the run. Lines 1980-1985, 1992-1994, 1998-2000, 2003-2006 never ran (errors, fixups, nested functions). Not tried: -fsyntax-only, setup-failure recovery (func_check_no_setup), save_body_cut, TCC_CHECK_ALL_STATICS (the one path where codegen follows the check), yasc, object symbol-table comparison, block-scope alias or asm label.

## `gen_function_errored_end`

- hash: 8eb38a0ff4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Undoes what gen_function_body set up for a body whose parse errored (pops locals, cleanups, labels, diff fixups, nested-function token strings, frees IR) and marks the function never inlined and compiled.

**Needs.**  1. Every per-function global (local_stack, labels, nested_funcs, fixups, depth counter, vstack, recover, outlived locals) is restored to its pre-body state.
2. The Sym is never inlined later (its tokens hold the error).
3. Nothing reaches the object: check_only is raised while popping.
4. vla_param_exprs saved by the declarator are freed (by someone).

**Checked by.**  1. lines 907-926, 946-955 (label_pop at 913, fixups 914-919, nested 920-926); check_vstack at 949.
2. lines 929-936.
3. lines 906, 927.
4. NOTHING here: freed later by tccgen_finish (see vla_param_exprs_free comment); not checked further.

**Tried.**  Programs out/a4.c, a5.c, a6.c: errors after a forward goto, in a body with a VLA parameter, and with nested function + label-difference table; each followed by a good function. All "same", no ICE, later functions compiled. Lines 912 and 916-924 are the only ones not reached by a4; a6 reached all but 912.

**Open.**  Errors inside a nested function body itself and error during the VLA parameter setup (gen_function_recovered path) were not tried; the two cleanup copies (this and gen_function_recovered) must agree and were only compared by reading.

## `gen_function_check_only`

- hash: 9e36ccb664
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the body parse for diagnostics only through gen_function_recovering with check=1.

**Needs.**  none beyond the types (it is a one-line wrapper).

**Checked by.**  Reached by a4.c-a6.c (3 of 3 lines).

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `gen_instrument_call`

- hash: e154475383
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits IR for `hook(this_fn, __builtin_return_address(0))` as a void call with two params at function entry (or exit).

**Needs.**  1. tcc_state->ir exists and the vstack has room for 3 entries.
2. The call-id and param encodings match what a normal call emits (FUNCPARAMVAL index 0,1; FUNCCALLVOID argc 2).
3. LR is saved (force_lr_save) so the return-address read works in a leaf.
4. The vstack is balanced afterward.
5. The hook itself is not instrumented (recursion): by the hook's no_instrument_function attribute, not here.

**Checked by.**  1. callers: gen_function_body (line 1131) after IR creation.
2. lines 2058-2070.
3. vpush_return_address sets force_lr_save (misc.c:109).
4. line 2071 pops 3.
5. caller line 1129 checks func_no_instrument for the function itself only.

**Tried.**  out/a3.c: instrumented function with int/long long/double args, early returns and a loop; hook run counts, non-null args and function address checked at -O0 and each level; 19 of 19 lines ran, same. out/a1.c is `o0` but not a bug: its `#pragma comment(option, "-finstrument-functions")` is under `#ifdef __TINYC__`, so the hosts build it uninstrumented and print `0 0` for the hook counts where tcc (rightly) prints `1 1`.

**Open.**  The exit hook call site (other file) and variadic/struct-return/noreturn functions under -finstrument-functions were not tried.

## `func_vla_arg_code`

- hash: 471000971d
- status: draft
- report: vla-pointer-param-bound-never-evaluated.md, vla-param-bound-binds-later-parameter.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Evaluates a saved VLA dimension of a parameter's type into a stack slot (dimension * element size), recursively for inner types, and frees the saved tokens.

**Needs.**  1. Each dimension expression is evaluated once, in scope of the right parameters.
2. The slot is stored before the body reads it.
3. The recursion reaches every VLA level, including pointer-to-VLA params.
4. The saved token buffer is not freed twice.

**Checked by.**  1. NOTHING for scope: open report vla-param-bound-binds-later-parameter.md.
2. line 2087-2102.
3. NOTHING: the caller only recurses when arg->type.ref has VT_VLA, see open report vla-pointer-param-bound-never-evaluated.md.
4. lines 2104-2111 clear the inner-exprs table and the pointer.

**Tried.**  out/a2.c (pointer-to-VLA parameter `int (*q)[n]`, sizeof *q) ends with rc=1 at -O0: the known open report vla-pointer-param-bound-never-evaluated.md (Opus: `g` alone HardFaults at -O0 and -O1). out/a7.c (Opus; `int b[m][side(m)]` with -fsanitize=bounds): same, 30 of 30 lines ran.

**Open.**  The two reports cover the unmet conditions; no other path found.

## `vla_param_exprs_free`

- hash: f531b11e0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the saved parameter-dimension token buffers and the table.

**Needs.**  1. Every entry's tokens are still owned by the table (not consumed elsewhere) so no double free.
2. Called once after both evaluation and error paths.

**Checked by.**  1. func_vla_arg uses the borrowed buffers with alloc=2, so they are not freed by end_macro (line 2167).
2. function.c:1990 and func_vla_arg line 2183; tccgen_finish for the error path.

**Tried.**  out/a3-a5.c ran it; a4, a5 hold error and VLA parameter functions; no double free under hosts' ASan builds of the tcc not available, only crashes were looked for: none.

**Open.**  No ASan build of tcc was used.

## `func_param_bound`

- hash: 98fd389514
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For -fsanitize=bounds, pushes the parameter's local value on the vstack and hands it with its dynamic size to ubsan_param_bound, or pops the size if the parameter has no matching local.

**Needs.**  1. The local found by name is the same parameter (same type ref).
2. The value has the lvalue form the body sees (register param vs stack slot).
3. With dynamic, the size under it is popped on every path.

**Checked by.**  1. line 2133 compares type.ref only; a shadowing name is not compared further.
2. lines 2139-2142.
3. lines 2135-2136 and ubsan_param_bound.

**Tried.**  out/a7.c (Opus; `#pragma comment(option, "-fsanitize=bounds")`, in-bounds `int p[n]`, `char s[16]`, `int a[side(n)]` parameters): same, 9 of 13 lines ran (not the no-matching-local return).

**Open.**  A parameter name shadowed by another with the same type ref (e.g. two parameters `int a[4]`, `int a2[4]` do not share names) was not tried; the sanitizer path as a whole is open.

## `func_vla_arg`

- hash: 646171c066
- status: draft
- report: vla-param-bound-binds-later-parameter.md, vla-pointer-param-bound-never-evaluated.md, late-reopt-replay-drops-vla-param-bound-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At function entry, evaluates each pointer parameter's VLA dimensions (inner ones via func_vla_arg_code, outermost from the saved table) for their side effects, applies the bounds sanitizer, and frees the table.

**Needs.**  1. Every VLA dimension of every parameter is evaluated exactly once, in order.
2. Names in a bound resolve as at declaration.
3. Pointer-to-VLA parameters are covered.
4. The saved table survives until the function is compiled (also for late reopt).
5. Stack balanced after each parameter.

**Checked by.**  1. loop 2152-2182; a2.c: side effect count was 2 for two bounds, as hosts.
2. NOTHING: vla-param-bound-binds-later-parameter.md.
3. NOTHING: vla-pointer-param-bound-never-evaluated.md.
4. NOTHING: late-reopt-replay-drops-vla-param-bound-store.md.
5. lines 2173-2176, 2181.

**Tried.**  out/a2.c (side-effecting bounds in `int a[side(n)]` and `int b[m][side(m)]`) printed the same as hosts for those; out/a5.c an erroring function with a VLA parameter: same.

**Open.**  Lines 2158, 2174, 2181 and the sanitizer paths were not reached by a clean run.

## `gen_function_recovered`

- hash: 80ac3fc662
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Restores frontend/compiler state after an error outside `gen_body_recovering`, and either skips past `}` or re-parses the body in check-only mode without setup.

**Needs.**
1. `s1->check_only` balances back to what `recover_restore` restored, and nothing emitted during recovery reaches the object.
2. All `local_stack` entries, `global_label_stack` entries (marking unresolved `LABEL_FORWARD` as `LABEL_DEFINED`), `label_diff_fixups`, and `nested_funcs[i]->func_str` added since `fr` started are cleaned up.
3. `sym->type.ref` is marked un-inlinable and compiled; `local_scope`, `cur_text_section`, `funcname`, `func_vt`, `func_var`, `ind`, `func_ind`, `split_func_start`, `cur_func_sym`, `nocode_wanted`, and `s1->ir` are reset; `gen_function_depth` and `outlived_locals` match `fr->depth_inc` and `fr->outlived_mark`.
4. When `fr->phase == 0` and the lexer is still at `fr->buf_ptr`, macro expansions pushed during setup (such as `func_vla_arg`) are popped back to `fr->mstack` and `tok`/`tokc`/`file->line_num` are restored to `{`.
5. On `fr->phase == 1` (`gen_body_recovering` already parsed `}`), `next()` consumes the closing `}`; on `fr->phase == 0 && tok == '{'`, the body is checked once via `gen_function_check_only` (`func_check_no_setup = 1`), or skipped with balanced `{`/`}` if setup failed again.
6. Any remaining `vla_param_exprs`, `tcc_ir_check_end()` state, and `CONFIG_TCC_DEBUG` `dump_ir` overrides do not corrupt subsequent functions.

**Checked by.**
1. `function.c:749, 773` (`check_only++` / `check_only--`), `core/recover.c:209` (`recover_restore`).
2. `function.c:750-772` (`if (fr->started)`).
3. `function.c:774-802`.
4. `function.c:805-817`.
5. `function.c:818-841`.
6. NOTHING in `gen_function_recovered` (`vla_param_exprs` freed in `gen_function_check_only_1:1996` on retry or `state.c:443` at finish; `irverify.c:372` disables `V.on` when `nb_errors > 0`; `dump_ir` override is `CONFIG_TCC_DEBUG`-only).

**Tried.**  `out/recov_3.c` (`// diag: -Wall`, `phase == 1` invalid inline asm in `bad_asm` followed by `ok_after`): 39 of 67 lines ran; `bad_asm` recovered and `ok_after` still reported its own diagnostics. The `phase == 0` branch (`805-840`) could not be reached via `judge` because `post_type` in `declarator.c` rejects bad VLA bounds before `gen_function`.

**Open.**  Whether any non-VLA error in `knr_params_receive` (`function.c:1126`) or `func_vla_arg` after `post_type` can reach `805-840`, and whether a `phase == 1` error inside `compile_nested_functions` leaves parent `dump_ir` or `tcc_ir_check_end()` stale.
