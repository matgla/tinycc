# source/opt/flat/dce/infinite_self_recursion.c

## `tre_body`

- hash: 046e39657f
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  It turns every tail self-call of one body (`return self(args)`, `return A op self(args)`) into a jump back to the body's head — writing the arguments into the parameters and, for an op site, `acc = acc op A` — wraps every other return of the body in `acc op X`, and then moves the head's exit block behind the body; it returns the number of sites turned into jumps.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. All sites of one body use the same op, or the body is left alone.
2. An accumulator is built only when the function returns a 32-bit `int`.
3. The op is associative and commutative on 32-bit two's complement, and `acc` starts at its identity.
4. A converted site returns exactly the self-call's result: that value is used once and is defined by the call, or by the op that reads the call.
5. The site is a tail call: nothing runs between the call and the return, and no other path enters the return or the op.
6. The op's other operand `A` holds before the jump the value it held after the call.
7. Every parameter gets exactly one argument at the site, and there is no extra argument.
8. The arguments arrive at the jump with the values the call would have passed.
9. The parameter write reaches the next trip in the form in which the body reads the parameter.
10. The body is entered only at its head, so `acc` is initialised once per frame, and a jump back to the head does not initialise it again.
11. A jump that lands inside the body still lands on the instruction it landed on.
12. No local's address is taken (the next trip must not reuse a fresh frame), and no VLA, inline asm, setjmp, nested function or varargs.
13. Every return of the body — including one inside a loop, and one left unconverted because there are more than 64 sites — yields the frame's accumulated value.
14. Inserting instructions keeps the bounds of every body right.
15. The exit-block swap changes placement only: every jump and switch-table target follows, and the exit block stays entered by falling through only.
16. In an expansion body, every write to the return variable is a return of that body.
17. The new instructions carry the line number of the instruction they replace.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or NOTHING.

1. 641-642 (`acc_op != op` returns before any change).
2. 646, with `acc_ok` from `infinite_self_recursion.c: tcc_ir_opt_tail_recursion` (838).
3. 194-203 (`tre_identity`) and 318 (the op's dest is INT32); ADD, MUL, AND, OR and XOR are exact modulo 2^32, so the reassociation cannot change a result.
4. 285-286, 292, 297 and 303-313 (`tre_uses` of the return temp and of the call temp is 1, and `A` is not the call temp), 359 and 367 (the return's source is a plain register).
5. 285 and 300-301 (adjacency, and no jump target on the return or the op), 354-362 (a function's `RETURNVALUE`), 369-378 (an expansion's write is followed by a `JMP` to the body's end that nothing else jumps to, or is the body's last instruction).
6. 300-301 (nothing between the call and the op) and 316 (a memory `A` only when the function writes no memory and calls nothing but itself); a register `A` is read at the call's position, before any parameter write (715-721).
7. 325-346 (one `FUNCPARAMVAL` per parameter index, `k >= nparams` refuses, `found == nparams`).
8. 693 (the copy sits at the argument's own instruction, so before the call and before every parameter write); 414-463 (`tre_arg_def`: one definition, inside the body at or before the call, ADD/SUB/AND/OR/XOR/SHL/SHR/SAR, INT32 dest, no barrel shift, VAR/PARAM operands, not a parameter already written, not redefined up to the call, used once).
9. 725-727 and 738 for the copy path; NOTHING for the recomputed path, which writes the register form (733) and drops `tre_var_dest`'s `store` (734).
10. 654-660 (the init at the body's head, `loop_head = at + 1`) and `opt/flat/loop/loop_ir_mutate.c: insert_instr_at` (60-68: a jump to the insertion point is moved to the following instruction).
11. NOTHING: `write_instr_at_nop` sets `is_jump_target = 0` (`opt/flat/loop/loop_ir_mutate.c:107`) on every slot `tre_put` overwrites — the call, each argument, and each return the accumulator wraps; 746 re-marks only the loop head.
12. 486-530 (`tre_function_ok`) and `infinite_self_recursion.c: tcc_ir_opt_tail_recursion` (784-787).
13. 750-776; a site left unconverted by the 64-trip guard (664) is right only because of 3, not because of a line.
14. 467-476 (`tre_insert`); `end >= pos` (474) grows a body that ends exactly at an insertion point by one instruction.
15. 542-624 (`tre_exit_last`).
16. NOTHING: 755 (`tre_writes_var`) takes every write to `ret_vr` for a return.
17. 482, 672, 754.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 9: c1.c and t1.c both have a parameter the body writes in slot form (`P0 <-- T2 [STORE]`) and a recomputed argument; both judged same, and in every dump the next trip reads the parameter in register form (`CMP P0,#1`, `T1 <-- P0 [ASSIGN]`, `V0 <-- P0 [LOAD]`). c12.c, t3.c (a pointer parameter recomputed as `p + 1`), t5.c and t7.c are same as well.
- 11: c2.c, c13.c (returns that are jump targets, wrapped by the accumulator), c6.c (an argument instruction at a join) and t12.c (a jump-target return inside an expansion body) are all same.
- 13: c10.c (66 operator sites) and t11.c (70 sites mixing plain and operator sites) are same; the guard ran out at 64 and the remaining returns were wrapped.
- 16: no program made an expansion body write its return variable twice on one path; the expansion bodies of c3.c, c5.c, c12.c, c19.c, c20.c, t5.c, t10.c and t12.c all carry accumulators and are same.
- 6: t2.c is not a usable test — the read of `A` is unsequenced with respect to the call and the hosts disagree (14/38/14/29 against 8/17/14/29); t8.c (a global read in a function that writes nothing) and t9.c are same.
- 15: the swap was checked against the pass-disabled IR in t1.c (a back edge to the head) and t13.c (a switch table in the body); in t9.c it refused an exit block that holds an inlined call's join label.
- Everything else: 33 programs judged, 32 same and 1 unclean (t2.c). Lines 642 and 692 of `tre_body` ran in none of them; 647 ran only in t6.c.

**Open.**  What was not looked at or is not clear; or nothing.

- 1: no program had two sites with different ops, so 642 never ran; it returns before any change.
- 9: no program was found in which a parameter is read in slot form and also has a recomputed argument. The frontend puts an extension between the two for a narrow parameter (c7.c: `SHL #24`, `SAR #24`), which keeps `tre_arg_def` away from it, and reads a 32-bit parameter in register form. If such a program exists, 734 is where it breaks.
- 9: `tre_var_dest` returns a 32-bit operand when it finds no slot form (405); on LP64 a pointer parameter written in register form would be cut to 32 bits. The judge builds for ARM, so this was not judged.
- 11: the lost flag was never shown to matter; the passes that read `is_jump_target` after this one were not inspected.
- 14: two adjacent expansion bodies, one ending exactly where the other is inserted into, were not constructed.
- 16: an expansion body that writes its return variable twice on one path was not constructed.
- 3: reassociating a signed ADD or MUL changes which intermediate sum overflows; the result is identical modulo 2^32, so no output can show it.
- t2.c stays in out/ as an invalid program. p1.c, p2.c, p3.c, probe1.c, probe2.c, probe3.c, probe_f2.c, v2.c and v4.c were left in out/ by an earlier session and were not judged.
- Read: the whole file. The caller (780-847) only as far as it decides `acc_ok`, the body list and the safety checks.

## `tre_site_core`

- hash: 60e508cb5e
- status: draft
- report: tail-recursion-loops-over-library-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Returns 1 and fills `s` when the TEMP returned at anchor `a` is a self-call's result, or `A op result` (op in
+ * & | ^), with one FUNCPARAMVAL per parameter, so `tre_body` may replace it by a jump.

**Needs.**
1. R is read only by the anchor.
2. Control reaches the anchor only through the op and the call (no entry in between).
3. The call is a direct call of this very function, and that definition is the one that would run.
4. The op is commutative and associative at 32-bit integer width.
5. One op operand is exactly the call result, unchanged in width; the result has no other reader.
6. A has the same value when read before the jump as after the call.
7. Each parameter gets exactly one argument of this call.
8. Nothing between call and return (conversion, cleanup, store) is dropped.
9. No invocation's frame is needed after the next one starts (address taken, setjmp, nested function).

**Checked by.**
1. 282, 286 (`tre_uses`).
2. 285 for the real instructions `a` and `d`. NOPs skipped by `tre_prev_real` are not tested for `is_jump_target`: NOTHING.
3. 292/301 (`tre_is_self_call`: same Sym). Weak or interposable definition: NOTHING.
4. 297 (`tre_identity`), 318; caller `tcc_ir_opt_tail_recursion` (`acc_ok`: int return).
5. 306-312 compare vreg numbers only, not the operand's btype; 318 tests the op's dest. Width of the use of t: NOTHING.
6. 316 with `tre_function_ok` (`memwrite`, address taken); `tre_body` reads A before the parameter writes.
7. 329-346.
8. 284, 300 (adjacent real instructions).
9. `infinite_self_recursion.c: tre_function_ok`. Library setjmp: NOTHING (see report).

**Tried.**
- 2: ternaries with a call in one arm, `&&`, statement expression with gotos (`tern.c`): same.
- 5: `(signed char)`, `(unsigned short)`, `(unsigned char)` of the call result (`cast.c`): same, but these stop before
  line 303, so the casts are separate instructions and the width test was never exercised.
- 6 (not a NOTHING): reads through pointer and global, post-increment through pointer, char/short/_Bool parameters,
  volatile local, local array element (`mem.c`, `vol.c`, `slot.c`): same.
- 9: library setjmp with global jmp_buf (`sj2.c`, `sj_plain.c`): hit.
- 3: `__attribute__((weak))` self-recursion compiles to `b.n f` (`out/weak.o`), so a strong override would not be called
  from inside the weak body. Seen in disassembly only: the override needs a second file, so not judged, no report.

**Open.**  Weak definitions (above): decide whether the loop is allowed. Some early-return lines (283, 319, 334, 342)
were not seen to run in every program. `tre_body` and
`tre_exit_last` were not reviewed.

## `tcc_ir_opt_infinite_self_recursion`

- hash: 0706ff3346
- status: draft
- report: noreturn-collapse-publishes-noreturn-on-shared-function-type.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  At -O2 and above, if a direct self-call is reached from entry through straight-line code, it replaces the whole body with a jump-to-self, marks the function noreturn (publishing that to callers unless weak) and returns 1.

**Needs.**
1. Every invocation reaches the self-call: no branch, return, trap or non-local exit before it.
2. No earlier instruction can leave the function or not come back (other calls, asm, longjmp, builtin apply/return).
3. Nothing before it returns twice, and no hidden entry can reach later code without first running the self-call.
4. The called symbol runs this body: not an external definition (gnu_inline) and not a strong override of a weak one.
5. No observable effect that a non-returning execution must keep is dropped (volatile, atomics, I/O). Plain stores are dropped on the assumption that unbounded recursion has no defined continuation.
6. The noreturn flag lands on something that belongs to this function alone.
7. A weak body publishes nothing to callers.

**Checked by.**
1. lines 54-60, 71, 75.
2. lines 41-51, 61-70.
3. lines 64-67 (builtin forms), line 51 (library setjmp is a call); a computed goto is line 60.
4. line 45 compares Syms only. gnu_inline: the callee Sym differed in the one program tried (lines 47-48 did not run there, the call was not seen as self). Weak: NOTHING for the rewrite (line 129 guards only the published flag).
5. lines 105-106, 112-113 (volatile); atomics: line 51 or 61 presumably, not traced.
6. NOTHING: line 130 writes `type.ref`, which can be shared (the open report names this line).
7. line 129; a `weak` added by a declaration after the definition: NOTHING.

**Tried.**
- 4 (gnu_inline `abs` calling the external `abs`): gi.c, same, not collapsed.
- 4 (weak): misc.c, object inspected only: `w` with alias `wa` is collapsed to `b.w .`. A strong `w` in another unit would leave `wa` looping where it should call the strong one and return. Not judged: it needs two units.
- 5: misc.c, object inspected: volatile struct copy both ways, bit-field, array element, cast pointer, `__atomic_store_n`, `__atomic_fetch_add` (with and without -minline-atomics) all keep their accesses before the call.
- 1, 3: lbl.c (collapsed body with a static label table, caller keeps its other path), same; early.c (`&&`, `?:`, exit before the self-call), same, not collapsed; nl.c (__builtin_longjmp before the self-call), same, not collapsed.

**Open.**
- Weak: the two-unit case (condition 4) was never run, so no bug report is filed. Likely fix: return 0 when `func_sym->a.weak`.
- Late `weak` (condition 7) not tried.
- Weak coverage of the rewrite itself: only lbl.c collapsed under the judge; an infinite recursion cannot be executed, so "same" says little.
- Nested-function non-local goto not run (the host clang rejects nested functions).

## `tre_exit_last`

- hash: 492404c660
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  In a loop shaped `CMP; JUMPIF c->B0; E; B0: body; JMP`, it swaps E behind the body, inverts the JUMPIF to
target E, and remaps jumps and switch tables.

**Needs.**
1. The CMP/JUMPIF pair is the head, and inverting `c` is the exact negation on those flags (no unordered float).
2. Every other reader of those flags still sees them.
3. E does not fall through, so nothing flows from E into what follows its new place.
4. The body does not fall through into E's new place, and nothing after b1 relied on falling in from E.
5. The only fall-through into E is from the JUMPIF; other entries are remapped.
6. Every instruction index held outside the quads (jumps, switch tables, labels, asm goto, frame scopes, switch_heads,
   other bodies' bounds) is remapped or harmless when stale.
7. `is_jump_target` is right afterwards.
8. The ranges [e0,b0) and [b0,b1] are inside the function and disjoint.

**Checked by.**
1. 547, 550, 573-575. A float compare is a different op or a call followed by an integer CMP, so 547 does not take it
   (from the IR's design; the FCMP emission was not read).
2. 600-602: both successors are still reached from the same JUMPIF with unchanged flags.
3. 567-570.
4. 555 (b1 is JUMP), 567-570.
5. 562 (is_jump_target, JUMPIF, SWITCH_TABLE, IJUMP), 583-597, 601.
6. Jumps 583-590; switch tables 591-597; frame scopes 603. Labels and asm goto: infinite_self_recursion.c:
   tre_function_ok rejects INLINE_ASM and IJUMP. Other bodies: tre_body runs the expansions before the function.
   switch_heads: NOTHING here; switch_head.c: sh_shape_ok revalidates each record against the code.
7. 604-623.
8. 555.

**Tried.**
- 6 (switch_heads): c.c, three switches in the body behind a long exit; same. By reading, a record that passes
  sh_shape_ok gives a permutation that keeps control flow even with a wrong `e`, except that a cut between CMP and
  JUMPIF would put a JUMP between them. No program built for that coincidence.
- a.c: jump-table switch in the body, 64-bit, unsigned and double exit tests, void return; same.
- b.c: self-expansions (fib shape), accumulator, block-scope structs in exit and body, inner loop; same.
- c.c: goto from the body into the exit (the guard at 563 ran); same.
- d.c: two recursive calls in a void function, block-scope arrays, several tail sites, noreturn call in a guard; same.

**Open.**  The stale switch_heads cut between CMP and JUMPIF (above) is argued, not attacked. The conditions are
attacked, not proved. Lines the judge listed as not run in any program: 546-548, 551, 556, 575. Debug line tables and the x86_64 target were
not looked at.

## `tre_prev_real`

- hash: 6c43e1a02a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the nearest non-NOP instruction before I, or -1. Trivial.
**Needs.**  none beyond the types.
**Checked by.**  n/a (callers compare the result with b->head, tre_site_core:285).
**Tried.**  p1-p9 (judge): same.
**Open.**  nothing.

## `tre_next_real`

- hash: ee5ffa8518
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the nearest non-NOP instruction after I, or next_instruction_index. Trivial.
**Needs.**  none beyond the types.
**Checked by.**  n/a (tre_site_at:370/377 compare with b->end).
**Tried.**  p3, p5, p6 (expansion path): same.
**Open.**  nothing.

## `tre_identity`

- hash: e3b3d6fded
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For ADD/OR/XOR/MUL/AND gives the identity element (0, 0, 0, 1, -1). Trivial: a "no" (SUB, shifts) is always safe; all five are associative and commutative mod 2^32.
**Needs.**  none beyond the types.
**Checked by.**  n/a (the 32-bit width and int return type: tre_site_core:318, tre_function_ok caller acc_ok).
**Tried.**  p2 (ac2 MUL, ac4 OR, ac1 ADD), p6: same.
**Open.**  nothing.

## `tre_uses`

- hash: fa2357e488
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts the value uses of vreg VR in all non-NOP instructions (non-defining dest, src1, src2, the fourth operand of MAC/SELECT/LOAD/STORE_INDEXED).
**Needs.**
1. Every operand slot that can name VR as a value is looked at.
2. A dest that names VR without defining it is a use, a defining one is not.
**Checked by.**
1. Lines 217-228: has_dest/src1/src2 plus the SLOT3 ops; op_props.c lists the SLOT3 ops as MLA, UMAAL, SMLA**, SELECT, FMA/FMS/FNMS, LOAD/STORE_INDEXED, which the test at 225 covers (UMAAL through tcc_ir_op_is_mac).
2. Line 218 via irop_dest_defines_vreg.
**Tried.**  p2-p9: counts agreed with the rewrites (no miscompile).
**Open.**  Any op that carries a fourth vreg operand without IROP_A_SLOT3 (none found in op_props.c).

## `tre_is_self_call`

- hash: 4a84fa1df0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Instruction I is a FUNCCALLVAL whose callee symbol is SELF. Trivial predicate: "no" is safe.
**Needs.**  none beyond the types.
**Checked by.**  n/a.
**Tried.**  p2-p9: same.
**Open.**  nothing.

## `tre_param_btype`

- hash: 72b1b8981c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  IR width of a parameter: INT64 for pointers when PTR_SIZE is 8, else INT32. Trivial table lookup (ARM: always INT32).
**Needs.**  none beyond the types.
**Checked by.**  n/a (tre_type_ok limits the types to <= 32 bit ints and pointers).
**Tried.**  p1, p8 (uchar, schar, ushort, short, _Bool params): same.
**Open.**  x86_64 build not run.

## `tre_type_ok`

- hash: e8553e2bd6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The type is int, short, char, bool or a pointer. Predicate where "no" is safe; a "yes" lets the rewrite copy the value as a 32-bit word.
**Needs.**
1. For the narrow types the argument value in the vreg is already truncated to the parameter type.
**Checked by.**
1. The frontend's cast on the argument (not in this file).
**Tried.**  p1 and p8: narrow params and results with ADD/SUB/OR/XOR/SHL/SHR, n+n and swaps of uchar params; all agree at every level.
**Open.**  nothing.

## `tre_writes_var`

- hash: e71b8ec2f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Instruction I is a STORE or ASSIGN whose dest defines vreg V; used to find an expansion's return write.
**Needs.**
1. The dest is the whole variable V, not a part of it.
**Checked by.**
1. irop_dest_defines_vreg (line 276), ret_vr is a scalar INT var (tre_type_ok on the return type).
**Tried.**  p5, p6 (expansion shapes with several returns, r += g, switch): same.
**Open.**  nothing.

## `tre_site_at`

- hash: d6e43d262d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether instruction A anchors a tail site (a plain RETURNVALUE of a temp, or in an expansion the `ret_vr <- R` plus `JMP end`) and fills S via tre_site_core.
**Needs.**
1. The returned value is a plain temp register, not an lval.
2. In an expansion the next real instruction is the JMP to the end (or the end itself), and that JMP is not a jump target.
3. Nothing else runs between the return write and the end of the expansion.
**Checked by.**
1. Lines 359, 367.
2. Lines 370-378 (`jq->is_jump_target` at 373).
3. Line 369 (tre_next_real skips NOPs only).
**Tried.**  p5, p6 (x1..x8: expansion with r = f(); return r, r += g, r in if/else, while loop, switch, ternary result): same.
**Open.**  A site where the JMP end is a jump target of a hidden entry; not constructed.

## `tre_var_dest`

- hash: e4f9750a4b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the in-place (stack-slot, lval, local) operand form the frontend uses for variable V and returns it with *store=1, else a plain vreg operand.
**Needs.**
1. The form returned is the form every other access to V uses, so the register allocator sees one variable.
**Checked by.**
1. The scan at 386-403 takes the first instruction with that form; if V is mixed (some register form, some slot form), the first slot-form operand wins.
**Tried.**  p2, p3, p6 (swaps, in-place computed args, expansions): same.
**Open.**  A parameter accessed in both forms in one function; not found.

## `tre_arg_def`

- hash: 0dd1048fac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  When argument temp X has one definition, a plain 32-bit ADD/SUB/AND/OR/XOR/shift of immediates and variables/parameters, and one use, returns its index so the parameter write computes it in place.
**Needs.**
1. X is a temp with exactly one defining instruction inside [from, to].
2. The op is plain (no barrel shift, INT32 dest).
3. Each operand is an immediate or a VAR/PARAM value, not one of the parameters already written.
4. No instruction between def and call writes an operand.
5. X is used once.
**Checked by.**
1. 417-428.
2. 430-439.
3. 443-453.
4. 455-461 (dests that define the vreg); calls cannot write it because tre_function_ok rejects address-taken variables and nested functions.
5. 463 tre_uses.
**Tried.**  p2/p3/p6/p8: args `a+1, a+b`, swaps `b-a, a+b`, narrow params: same. Line 459-460 (operand written between def and call) was never reached: an unsequenced-free program that has a temp def, then a write of its operand, then the call was not found (a temp is made from a var only inside one expression, whose operand writes are unsequenced).
**Open.**  Lines 459-460 not exercised; the case needs an optimizer that sinks a definition past a write.

## `tre_insert`

- hash: 0a2a1c3485
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Inserts a NOP at POS (jumps fixed by insert_instr_at) and shifts the heads and ends of all bodies to follow.
**Needs.**
1. Every body whose head is after POS moves; every body whose end is at or after POS moves.
2. A body whose head equals POS keeps its head (new code goes before the body).
**Checked by.**
1. Lines 472-475.
2. Line 472 (`head > pos`), the caller `tre_body:656` relies on it for the acc init.
**Tried.**  p5, p6: expansions with an accumulator (x4, x8, h2, h3): same. Line 473 never ran (no body after another body's insert point).
**Open.**  Line 473 (body head after the insert position) never run; multiple expansions of one function with an accumulator in a later one.

## `tre_put`

- hash: c56431f0ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes an instruction into the NOP slot at POS and sets its line number.
**Needs.**
1. The slot is a NOP.
**Checked by.**
1. Callers: tre_insert gives a NOP, or the call/return slot was set to NOP first (tre_body).
**Tried.**  p2-p9: same.
**Open.**  nothing.

## `tre_function_ok`

- hash: d61a86939f
- status: draft
- report: tail-recursion-loops-over-library-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Function-wide safety check: no asm, setjmp-like ops, VLA, computed jump, address of a frame slot or address-taken variable; sets *memwrite when the function writes memory or calls anything other than itself; needs at least one self call.
**Needs.**
1. Nothing in the function returns twice or leaves through a hidden entry.
2. No local's address is taken.
3. *memwrite is 1 whenever any memory other than a plain local scalar slot may be written.
**Checked by.**
1. Lines 495-499 for the IR ops; NOTHING for a library `setjmp` call (known: tail-recursion-loops-over-library-setjmp.md).
2. Lines 518-522.
3. Lines 500-504 and 524-529.
**Tried.**  p7 (g += n, g ^= n, *p++, ga[i] += n, gs.b++, --g, g = g*3+n, *p = *p + n, each followed by `f(n-1) + <that memory>`): the rewrite was refused in all, the outputs agree. p2 ac2/ac3 (read-only memory) rewritten, same.
**Open.**  Non-STORE ops that write memory but lack IR_HZ_MEM_WRITE (op_props.c only gives it to CALLARG_STACK, INIT_CHAIN_SLOT, STORE*, BLOCK_COPY); an ASSIGN with a memory dest was not seen.

## `tcc_ir_opt_tail_recursion`

- hash: 857c111a61
- status: draft
- report: tail-recursion-loops-over-library-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  At -O2+, turns `return f(args)` and `return A op f(args)` (op in + | ^ * &, int return) in the function and in the frontend's one-level self-expansions into parameter writes and a jump to the head, with an accumulator for A op.

**Needs.**
1. The function is not variadic/nested, params and return are int-like, and the counted params match the IR's.
2. No local or parameter has its address taken, no VLA/asm/setjmp-family/returns-twice call, so a fresh frame per iteration is unobservable.
3. The call result is used once and only by the return (or by the one acc op) directly after it.
4. All sites of a body use the same acc op, it is commutative and associative with a correct identity, and the return type is 32-bit int.
5. A (the other operand) has the same value at the call slot as after the call: no memory write or other call between if A is memory.
6. Argument values are fixed before any parameter is overwritten (copy into temps, or recompute in place only if no operand was already written or is written in between).
7. An argument keeps its parameter type after the rewrite (narrow types truncated; INT32 assign suffices).
8. Insertions keep jump targets and the bodies' bounds in step; the exit-last swap preserves all targets.
9. A function that calls library setjmp (returns twice) is not looped.

**Checked by.**
1. 785-789, 811-825.
2. tre_function_ok 495-499, 518-522 (a frame-slot address, addrtaken flag).
3. tre_site_core 282-286, 312; tre_site_at 359-368.
4. 641-647, 198-200 (identity; commutativity by the op list).
5. 316-319 (memwrite for a memory A); a vreg A is read before any parameter write (718 precedes 722).
6. 690-693 temps at the argument's place; tre_arg_def 451-461 (written params, writes in between), 463 (single use).
7. 438 (INT32 dest of the recomputed def); narrow-type casts are separate ops the frontend emits (not proved).
8. tre_insert 470-476; tre_exit_last TRE_MAP 581-590 (switch tables too) and 604-623.
9. NOTHING (known: tail-recursion-loops-over-library-setjmp.md).

**Tried.**
- 3. unsigned char/short/signed char/_Bool parameters with in-place arithmetic arguments (t1.c): same.
- 5. acc + global, `*p * f(p+1, ..)`, xor, swapped args, parameter shifts (t2.c, t3.c): same.
- fib-shaped non-tail calls plus one tail site, acc held by a call temp (t4.c, t5.c, t6.c): same.
- self-expansions (the recursive function not noinline; lines 795-804 ran, in u5-u9 only; t1-t6 never reached them): u5-u9 with acc ops, an early `return r` between, a pointer written through `*p`, narrow char argument chains: same.

**Open.**
- Expansions where an expansion's A is an outer variable and both bodies loop were tried only a few shapes; tre_exit_last's E/B0 layout rules (542-623) hardly ran in varied shapes.
- 7 (narrow-parameter truncation) rests on the frontend; K&R definitions and `__attribute__((weak))` self-calls not tried.
- The 64-iteration guard (664) and nb>1 expansions (4 max) not exercised.
