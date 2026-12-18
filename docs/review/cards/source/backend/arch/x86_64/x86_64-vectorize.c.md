# source/backend/arch/x86_64/x86_64-vectorize.c

## `tcc_ir_opt_x86_vectorize`

- hash: d349f1ff13
- status: draft
- report: vectorize-dowhile-skips-first-iteration.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Finds counted inner loops (bottom-tested `i<n`, top-tested `i<n`, `p<end`, `for(;n;n--)`, `while(n--)`) and inserts before each a call to `__tcc_vloop#idx` (SSE kernel, via vz_analyze/vz_walk, not in this review) that does the leading groups of lanes, then leaves the original scalar loop as the tail. Returns the number of loops rewritten. x86_64, -O2 only.

**Needs.**
1. The function has no computed goto, asm goto, inline asm, switch table (the CFG is plain).
2. The only way into the loop is the header h (vz_only_backedge) and no jump lands inside the body (vz_no_side_entry).
3. The loop shape is what the matcher assumes: back edge, header/test form, i a plain non-address-taken int vreg, bound invariant.
4. The scalar loop left after the call behaves exactly as if the vector part had been its first iterations (i, pointers, counter, reduction updated by k elements).
5. For a bottom-tested loop the body must run once before the first test; so the post-call exit check must not fire when no iteration has run.
6. For a top-tested loop the exit check after the call is the loop's own test, so it is correct.
7. Instruction indices stay right after tcc_ir_insert_instructions_before (j += n; exit_to jump target flagged; later loops' h shift).
8. Reduction accumulators are plain ints (acc_dest) and updated by the call result.
9. Narrow (char/short) lanes or widened int lanes are chosen consistently with the memory width (vz_int_lanes), no reduction in narrow lanes.
10. Value restriction: stores/loads in the body do not alias across lanes unless runtime checks cover them (vz_checks) and the loop has a worthwhile vector memory access.

**Checked by.**
1. vectorize.c 2328.
2. vectorize.c 2419-2422 (vz_only_backedge 2137; vz_no_side_entry 2120; also rejects SWITCH_TABLE/IJUMP outside).
3. 2339-2416, 2352 (vz_plain_int_var 230), 2306-2309 (vz_invariant 308).
4. 2503-2571 (counter/pointer update by k; acc OP= lo32; i = r) for the shapes tried; vz_find_ivs 2276 requires step -1 / power of two <=8.
5. NOTHING (2572-2578 emits the exit CMP unconditionally: new bug, see report).
6. 2572-2578 for the shapes tried.
7. 2579-2580, 2577; p7 (several loops) same.
8. 2465 (acc_dest plain int), 2304 (vz_analyze).
9. vz_int_lanes 2154-2197, 2304, retry with force_widen 2428-2458; walk itself not reviewed.
10. vz_checks 1780-1824 for same-array offsets; the args (bases) overlap tests are in the runtime kernel, not reviewed.

**Tried.**
- 5: p6.c/p5.c do-while with n = 0 and -3: hit (report). Fails at -O2, n >= 1 correct.
- 4/2 top-tested for/while forms: p7.c (`i<n`, `i<=n`, `i+=2` start 1), p8.c (`while(n--)` size_t, `p<e` pointer, `for(;n;n--)` unsigned), p4.c (`p!=end`, uchar `>>1`), p3.c (`while(c--)`, `while(n-- > 0)` with negative n): all same, vectorized per TCC_VZ_DEBUG for most of them (p3.f and p4.g refused by the walk).
- 10: only one-array in/out loops tried, with a+1 / b offsets and non overlapping arrays; overlapping arrays and `a[i]=a[i+d]` not tried.

**Open.**
- vz_walk, vz_checks details, the runtime kernel (__tcc_vloop in the x86 backend), vz_slot/vz_names/vz_read_of, reductions, float lanes: not reviewed (functions called, only the driver at 2326-2586 and its helpers in code.md were read).
- Overlapping-pointer and a[i]=a[i+d] cases, 64-bit counters beyond 32-bit range, and loops with a `break` inside the body not attacked.
- Programs used `int` only; `size_t` = 64 bit here.

## `vz_walk`

- hash: af053ef7f6
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Walks the loop body [lo, hi] once in IR order and builds the vector-loop descriptor (nodes, predicates, reduction, inductions, loads and stores); returns 1 only if every instruction is lane-wise computable, else 0 (VZ_FAIL).

**Needs.**  (x86_64 only, -O2; vectorize.c line numbers of the tree)
1. Every instruction's lane k depends only on lane k of the same iteration; the only cross-iteration scalars are i, one reduction acc, pointer/count-down inductions.
2. Each variable written in the body is i (one unconditional `i+1`, no read after it), acc (one unconditional INT32 +,*,&,|,^ of a lane value), an induction (once, unconditional, step = element size), or a body-local named nowhere else (so never live out). A written PARAM is refused.
3. Temps defined in the body are used only in the body.
4. The path predicate at every instruction is exact: diamond joins are complete, JUMPIF uses the CMP right before it, the cond maps to the right lane compare (signed/unsigned, FP with NaN), a predicated redefinition keeps the old lanes, and the walk ends with predicate TRUE.
5. A store writes one element per iteration, unconditionally, with the memory element type the value has.
6. A load under a predicate reads an element that every iteration reads anyway (the vector loop reads all lanes).
7. Memory order: same base+offset is the same element in the same iteration (node order = execution order); every other store/access pair is ordered by a distance rule or checked at run time; invariant loads are checked against stores.
8. All nodes have one lane count; narrow memory in int lanes gets the reader's extension at each use; narrow lanes shift/truncate only where the bits are provably the same.
9. Lane integer ops equal the scalar ones (wrap, shift count 0..31, UBFX/SBFX, CVT int<->float32 only, FP ops unreordered; no division).
10. An "invariant" operand is really not written in the body, is no lval, and its variable is not address-taken or volatile; folded or cloned scalar arithmetic matches the scalar semantics.
11. Index forms are right: (long)(i+c) is sign-extended; a zero-extended index is never used as an address; pointer steps equal the element size.
12. Barrel-shifted second operands (type 1..3 only) are applied as the same lane shift.
13. Fixed tables (nodes 48, preds 32, joins 6, syms 128, ploads 16, ivs 4) end in failure, never an overflow.

**Checked by.**
1. 1230-1231, 1662-1663 (a def must be a TEMP or local via vz_set 362-375), 1232-1239 (unknown value = S_NONE, then vz_vec -1), default 1634-1637.
2. 1479-1487 (i), 1489-1514 (acc), 1652-1660 + 1665-1667 (inductions), vz_vars 1713-1773 (named outside the body 1761-1766), 1668-1669; PARAM: vz_set 362-375.
3. 1691-1706.
4. 1155-1160, 1184-1218 (targets, adjacency 1192-1197), 970-1011 (vz_pred_join), 1065-1109 (vz_cond_mask), 1034-1062 (vz_def_val), 1668.
5. 1366-1411 (1398-1400, 1407-1408).
6. 1639-1650, 1670-1690 (and vz_deref 880-886).
7. vz_checks 1780-1829 (another function: read, not reviewed in depth); order = vx_group node order (x86_64-gen.c:4683).
8. vz_node 635-641, 1240-1244, vz_xop 896-924, vz_elem_type 739-749, 1398-1400.
9. 1425-1462, 1602-1618, 1624-1625, 1568-1596.
10. vz_invariant 308-331, vz_uni_op 504-544, vz_scalar 452-480, 1310-1315.
11. 1301-1302, 1428-1441, vz_access_m 790-830, vz_index_val 832-841.
12. 1221-1224, 1245-1268.
13. 1213, 1647, 935, 1007, 376, 473, 635-636.

**Tried.**  29 programs, all "same" (x86 judge86; `long` not used as 64-bit assumption; TCC_VZ_DEBUG showed the loops vectorized):
- t01, t12, g1-g3, g11-g14: nested if/else, else-if chains, && / ||, local blends, int/unsigned/float random loops with reduction (about 80 vectorized loops).
- t03, t04, t05, t16: loop-carried and read-ahead dependences a[i+d] for d -9..9, store/store, mixed element sizes, invariant loads *k aliasing the stores, local arrays; load-before-store node order (t04 f,g,h,k).
- t06: live-out locals/params, carried t, written params: all refused, none miscompiled.
- t07, t13, t14: FP compares < <= > >= == != with NaN, negated, as select, `if (f)`, double, -0.0 (explicit compare); all six hold.
- t02, t08, t09, t10: char/short widen mode (sign/zero extension, compares signed/unsigned/mixed, shifts, mul, locals of narrow type); 16-lane narrow mode reached only by copies and `<<9`.
- t11, t17: unsigned/size_t/long/count-down/pointer loops, negative and INT_MAX starts, pointer read after step, a[i]/a[i+1]/a[i-1].
- t15: reductions + * & | ^ with start values, n = 0,1,3,4,5,8,59, float (refused).
- t18, t19: invariant folding/cloning, uni conditions, barrel-shift shapes (20 loops).

**Open.**
- Narrow-lane arithmetic (I8/I16 lanes: 1303-1306, 1446-1453, vz_nshl/vz_nshr pend logic 1113-1133, vz_vec 694-703) is hardly reached: every arithmetic char loop falls back to widen mode (fails at 1603 first); only copies and `x<<9` reach 16 lanes. Attacked, not proven.
- Limit overflows (13) were not driven by a program; checks read only.
- Node-order = execution-order (7) rests on x86_64-gen.c vx_group, only read.
- Not related to vz_walk, seen on the way (verdict "o0"): at tcc -O0..-O2 on x86_64, `if (x)` with `double x = -0.0` (and float) is taken as true (gcc: false). `int f(double a){ if (a) return 1; return -1; }` f(-0.0) = 1. Not in docs/bugs/README.md. judge86 can't call it "hit" (O0 differs), so no report file.
- Unreviewed ranges: none in vz_walk 1135-1708; helpers vz_cond_mask, vz_pred_*, vz_def_val, vz_deref read in full; vz_checks and the emitter only partly.

## `vz_msize`

- hash: a881a32963
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The memory size (1 or 2) of a char / short element when the loop runs int lanes over narrow memory; 0 otherwise (the lane's own size).

**Needs.**  none beyond the types.

**Checked by.**  lines 762-764.

**Tried.**  p05, p11 (widen loops vectorized by x86_64-tcc -O2, output as gcc).

**Open.**  nothing.

## `vz_nsize`

- hash: d36fb07f0e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  A memory node's element size: its `op` (the msize a widen load or store was made with), else the lane type's size.

**Needs.**  none beyond the types.

**Checked by.**  line 771 (only memory nodes read `op`).

**Tried.**  p05, p08 (checks on mixed sizes agree).

**Open.**  nothing.

## `vz_base_ok`

- hash: ea202059d6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether the uniform value v may be the base of an address: a pointer-typed cloned scalar, or a vreg temp of INT64 btype that is not an immediate, not FP and not read from memory.

**Needs.**
1. v is uniform.
2. a cloned scalar (v.scal >= 0) has INT64 btype.
3. an immediate or an FP value is not an address.
4. a pointer read from memory (is_lval, not a variable) is not taken as a base.
5. otherwise the operand is a vreg temp of INT64 btype (an address).

**Checked by.**
1. line 777.
2. line 780.
3. line 781.
4. line 783.
5. line 785.

**Tried.**  (x86_64-tcc -O2 against gcc -O2; the judge cannot run this file, see below) pointer parameters, global addresses and a cloned INT64 scalar as bases: p06, p07, p08 agree.  An address temp typed INT32 by the front end (`m[row]` with `row` a parameter: `LOAD_INDEXED T16`, T16 INT32) is refused by line 785 and the loop stays scalar: a missed vectorization, not a wrong one.

**Open.**  nothing.

## `vz_access_m`

- hash: 4614c1b511
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For the address value a it gives the node kind, the argument and the byte offset of the `type` elements (memory size `msize`) it addresses, when the access has stride 1; 0 when it has not.

**Needs.**
1. The element size is msize when set, else the lane's.
2. S_PIV: the pointer induction variable steps by exactly that size, so its start value is the base and the elements done are the index.
3. S_PIV: the base is the variable's read operand, passed as INT64.
4. S_PIV: the offset (a.off + delta) fits in int32.
5. S_ADDR: the index scale equals the element size, so `a.c` counts elements.
6. S_UNI: every iteration reads the same element (VN_LOAD_UNI).
7. S_ADDR and S_UNI: the base is an address (vz_base_ok).
8. S_ADDR and S_UNI: the offset (a.off + delta + a.c * size) fits in int32.
9. Any other kind of address (one computed from varying values) is refused.

**Checked by.**
1. line 792.
2. line 798.
3. lines 800-802 (the read operand is the value at the iteration's start: `vz_find_ivs`, not in this group).
4. line 809.
5. line 813.
6. line 819.
7. line 822.
8. line 829.
9. lines 820-821.

**Tried.**  p07: `for (p = a; p < e; p++)` forms with `*p`, `q[1]`, `p[2]` (load ahead), `p[1] = *p` (gets a run-time check), a signed char pointer loop, a descending second pointer: those vectorized agree with gcc.

**Open.**  nothing.

## `vz_index_val`

- hash: bfd9612646
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For an index value (S_IVX: (long)(i + c), S_IVS: that shifted by s) gives c and s; 0 for any other value.

**Needs.**  none beyond the types.

**Checked by.**  lines 834-839.

**Open.**  nothing.

## `vz_addr`

- hash: 45e6ebf7ab
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The S_ADDR value "uniform base b + ((long)(i + c) << s)", b's other fields kept.

**Needs.**  none beyond the types.

**Checked by.**  lines 846-850.

**Open.**  nothing.

## `vz_deref`

- hash: 32c2df975d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  An ALU operand o that reads memory through a temp's address becomes the element's load node, taken with the reader's signedness, and is recorded under the current predicate; 0 when o is no such read, -1 when the loop cannot take it.

**Needs.**
1. o is a memory read: lval, a vreg temp, not a variable or parameter itself.
2. The address (o without is_lval, INT64) is an access of stride 1 (vz_access_m), and the element type is one of the lanes.
3. A narrow element in int lanes is extended by o's signedness: the node's sign and the `ext` mark agree.
4. The load is recorded in the predicate's list, so that `vz_walk` checks every iteration reads it too.
5. The list is not full.

**Checked by.**
1. line 863.
2. lines 868-872.
3. lines 875 and 878 (same expression).
4. lines 880-886.
5. line 884.

**Tried.**  p14: reductions whose operand is a memory read (`s += a[i] * 259` on signed char, unsigned char times 100000u, ushort | signed char, `s ^= a[i] * 3 + 1`): vectorized by x86_64-tcc -O2, agree with gcc.  p10: `t > 0`, `t < 64` on a signed char value in int lanes agree.

**Open.**  The x86 IR also forms `CMP x***DEREF***,#0`: `vz_walk` does not call vz_deref for CMP, the value is S_NONE and the loop is refused (conservative).

## `vz_xop`

- hash: ae1f43208e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  In int lanes over narrow memory, a vector or index value read through an operand of char / short btype gets the extension the reader's type implies (AND mask, or a shift pair), unless its `ext` says the lanes hold it already.

**Needs.**
1. Nothing to do in narrow lanes, or for a reader of another btype.
2. Only S_VEC of VL_I32 and S_IV values are extended; others are returned as they are.
3. The wanted extension is 8 or 16 bits, zero- or sign-extending by the reader's `is_unsigned` (a ZEXT reads zero-extended).
4. A value whose `ext` equals the wanted one is left alone; `ext` must be a property of the node (loads get it at creation, xop results get the new node).
5. The AND mask / shift pair is made in VL_I32; failure gives S_NONE (the loop is refused).

**Checked by.**
1. line 898.
2. lines 899, 905-907.
3. lines 901-902.
4. line 903; `ext` is set only at the creation of a load node (vz_walk 1312 / 1360, vz_deref 878) and here (922), and never copied to another node.
5. lines 910-919.

**Tried.**  p05, p10, p11: int arrays with signed char, unsigned char arrays and narrow locals mixed, signed and unsigned readers, comparisons in int lanes (`b[i] < -5`, `(unsigned char)b[i] > 200`, `c[i] > 60000` on unsigned short): the loops x86_64-tcc vectorized agree with gcc.  Conversions in source (`(short)x`, `(schar)`) are an explicit SBFX in the IR, not an xop case: p12.

**Open.**  `vz_walk` calls vz_xop for ALU readers and comparisons but not for shifts, CVT_ITOF or the reduction operand; no program reached those with an unextended lane value, since the IR marks every source conversion explicitly.  Not shown false.

## `vz_pred_and`

- hash: b198783d61
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The predicate "parent AND (neg ? NOT mask : mask)": the entry met before, a new one, VZ_P_NONE under none, VZ_P_NONE - 1 when the table is full.

**Needs.**
1. Under no path everything stays no path.
2. Equal predicates share one entry (vz_pred_join and the cover check compare indices).
3. A full table is reported, not wrapped.

**Checked by.**
1. line 930.
2. lines 932-934.
3. lines 935-936.

**Tried.**  p04, p13 (the callers refuse the full value at vectorize.c:1206).

**Open.**  nothing.

## `vz_pred_mask`

- hash: 8e9294c727
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The mask node of predicate p: -2 for TRUE, -1 for none or failure, the stored node; a negated comparison becomes its opposite (int: bit 0 flipped; FP: cmpps predicate ^ 4), then ANDed with the parent's mask.

**Needs.**
1. A negated mask is the complement of the same comparison: int imm bit 0 is "opposite", FP predicates come in pairs 0/4, 1/5, 2/6 (NE is unordered-or, so its opposite is ordered EQ: right for a path test).
2. A predicate is its mask AND its parent's mask.
3. The AND has the lane type of the two masks; masks of different lane counts are refused by `vz_node` (lanes fixed by the first typed node).
4. Failure (-1) propagates and is cached.

**Checked by.**
1. lines 953-958; the imm layout: `vz_cond_mask` lines 1086 and 1108.
2. lines 960-963.
3. NOTHING in this function; `vz_node` line 639 refuses a second lane count.
4. lines 962, 964.

**Tried.**  For 3: p04 e1 / e7 / e8 (double comparison selecting int or float values, 2-lane mask with 4-lane values) are refused by the lanes check; e2, e5, e6 (same lane count) vectorized and agree.  I32 and F32 masks have the same lane count and no AND / OR of one of each was reached by a program.

**Open.**  An AND of an I32-typed mask with an F32-typed parent mask (both 4 lanes) passes line 962: bitwise, right if the emitter treats the node as integer whatever its operands' types.  Not reached by a program.

## `vz_pred_join`

- hash: 9cb8f37f67
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The predicate of a join of the n paths p[]: each diamond's two arms (same parent, same mask, opposite negation) give back the parent until no pair does, duplicates go, then an OR of the remaining masks (a new predicate with mask -1, node o); TRUE, or the full value, as soon as met.

**Needs.**
1. The paths of a join are the fall-through and the recorded jumps, each a predicate; a diamond's arms cover the parent exactly.
2. A predicate with mask -1 (an OR) is never taken for a diamond arm.
3. The OR has each mask's lane type: all masks of one loop have one lane count (else `vz_node` refuses).
4. p[a] < 0 ends with the full value; duplicates are removed.
5. A full predicate table is reported.

**Checked by.**
1. `vz_walk` lines 1145-1153 (the call), `vz_pred_and` 930-938 (the structure parent / mask / neg); lines 986-991 here.
2. line 986 (`x->mask >= 0`).
3. line 1003 type from the last m; `vz_node` 639.
4. lines 977-980, 984-985.
5. lines 1007-1008.

**Tried.**  p04 (a local set under one arm), p13 (two one-arm ifs, forward gotos with two labels, three arms): those the x86 compiler vectorized agree with gcc; the goto forms are refused by the cover check (vectorize.c:1689), conservative.

**Open.**  A forward jump that lands on an instruction whose fall-through path arrived under a predicate ANDed with another (not a diamond) falls to the OR: true on every lane but computed; right, slower.  Not a defect.

## `vz_same_sym`

- hash: 3fc038df70
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether two values name the same thing: kind, c, s, node, scal, off and pending shift equal; a uniform or address base with a scalar is that scalar, with an operand the same operand (vz_same_op).

**Needs.**
1. Two values with the same node and the same pending shift are the same value (`ext` and `bt` are not compared).
2. For a base with scal < 0 the operands are the same operand.

**Checked by.**
1. line 1015; `ext` is a property of the node (see vz_xop 4), `bt` of an S_UNI only decides whether it may be splatted.
2. line 1016.

**Tried.**  p04, p13: values redefined under a second arm are blended (vz_def_val), the equal case skipped; agree.

**Open.**  nothing.

## `vz_blend_type`

- hash: 82289e15e8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The lane type a and b are blended in: the type of the vector node among them, else an FP uniform's VL_F32 / VL_F64, else the loop's int lanes.

**Needs.**
1. A vector node's type is the only one it can be read in (`vz_vec` refuses another).
2. With no vector node both are UNI, IV or NONE: the result is refused unless both read in that type (vz_def_val line 1051).

**Checked by.**
1. lines 1022-1025; `vz_vec` line 707.
2. lines 1026-1029; NOTHING here, `vz_def_val` 1051 refuses.

**Tried.**  p04: int and float and double locals blended (e2, e3, e5, e6) agree; mixed int / double (e4, e9) are refused.

**Open.**  nothing.

## `vz_def_val`

- hash: 04cd8b0f75
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records "vr is now r under the current predicate": an unconditional definition, or the first one, replaces the value; a later one under a predicate is a select of r and the old value by the predicate's mask.

**Needs.**
1. A definition under TRUE, or the first one (no value recorded), needs no blend: on every path that reaches a use the later definition or the blend decides.
2. A body-local variable has no value from an earlier iteration or before the loop (`vz_vars`: written before any read in the body, named nowhere else); so "old" on the lanes off the predicate is the value of a path that did reach here.
3. A temp defined a second time (after its arms) is replaced, never blended with a stale value.
4. Equal old and new values need no select.
5. The select takes r in the blend type, the old value in it, the predicate's mask; any failure refuses the loop.
6. The select's `uni` flag: uniform only if value, old value and mask all are.

**Checked by.**
1. lines 1036-1044.
2. `vz_vars` lines 1730, 1739-1749, 1761-1766.
3. lines 1039-1042 (`vz_set` 372 refuses a temp that has a symbol).
4. line 1047.
5. lines 1049-1055.
6. line 1057.

**Tried.**  p04, p13 (see `vz_pred_join`): agree.  A variable read on a path that does not write it in this iteration is undefined in C (uninitialized, or named outside the body and refused by `vz_vars` 1763-1766).

**Open.**  nothing.

## `vz_cond_mask`

- hash: 5288252a32
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The mask node for JUMPIF's cond on the values the CMP before compared: an FP comparison (cmpps predicate by cond), or an int comparison GT / EQ with swap, unsigned and opposite bits; -1 when the comparison is of another type or cond is unknown.

**Needs.**
1. FP: only in int lanes with FLOAT32 / FLOAT64 operands; the predicate per cond matches the backend's reading of the flags (fcmp_cc: LT, LE, EQ ordered; NE, GE, GT unordered-or).
2. Int: only in int lanes with INT32 operands (or narrow ones in int lanes over narrow memory, extended by vz_xop).
3. Int: GT of the swapped operands is LT; the opposite of GE is LT, of LE is GT; unsigned for the U conds; EQ bit for EQ / NE with the opposite bit for NE.
4. The two vectors exist in that type; cond not listed gives -1.
5. `z->cmp_v1`, `z->cmp_v2` are the values of the comparison right before the JUMPIF.

**Checked by.**
1. lines 1067, 1074-1080, 1086.
2. lines 1088-1089.
3. lines 1093-1103, 1108.
4. lines 1083-1085, 1105-1108, 1080, 1103.
5. `vz_walk` lines 1194-1197 (the CMP must be the one at cmp_k).

**Tried.**  p03, p04, p10: `>`, `<`, `<=`, `==`, `!=`, `>=`, unsigned `>` and `<=`, `!x` (TEST_ZERO), float and double `>`: vectorized by x86_64-tcc -O2, agree with gcc.  A dereferenced CMP operand gives -1: the loop stays scalar.

**Open.**  The FP path is reached only by a one-arm `if` on a float comparison (the ternary is a SELECT op, refused); of those only same-type values vectorize (e6): the other conds of the FP table were not run.

## `vz_nshl`

- hash: 9db45b24cb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  In char / short lanes, `v << a` is kept pending on v (a later `>> a` may undo it, `vz_vec` makes it when v is used otherwise); S_NONE if v already has one, is not a vector or index value, or a is out of 0..31.

**Needs.**
1. Only one pending shift per value.
2. a in 0..31 (C: a shift count of an int is below 32).
3. The pending shift is made in the lane's width when the value is used: exact in the low bits (vz_vec 694-703).

**Checked by.**
1. line 1116.
2. line 1116.
3. `vz_walk` 1277-1281 (narrow lanes only), `vz_vec` 694-703.

**Tried.**  p12: `(short)(a[i] * 4096)` in short lanes agrees; `(short)(a[i] << 3) >> 3` is refused (the narrowing is an explicit SBFX in the IR, vectorize.c:1603) and redone in int lanes: agrees.

**Open.**  nothing.

## `vz_nshr`

- hash: 7810f3ddef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  In char / short lanes, `v >> a` is taken only as the undo of v's pending `<< a`, with w + a <= 32; otherwise S_NONE.

**Needs.**
1. The right shift is by the same amount as the pending left shift, of either kind (the 32-bit value (x << a) >> a is x again when no bit was lost: a <= 32 - w for a w-bit lane value).
2. No narrowing between the two shifts: in the IR a source conversion to a narrow type is an explicit SBFX, which the walk refuses in narrow lanes, so a pending value that reaches a `>>` was never narrowed.
3. w is the lane width of a narrow loop (this function is called only then).

**Checked by.**
1. line 1129 (`v.pend != a`, `32 - a < w`).
2. NOTHING here; `vz_walk` 1603 (SBFX / UBFX refused in narrow lanes).
3. line 1128; `vz_walk` 1262-1265 (`else if (bs)` after `!vz_narrow` took the other branch) and 1277-1281.

**Tried.**  For 2, the smallest program where it is false: a pending `<< a` whose value is narrowed to short and then shifted right by a: `b[i] = (short)(a[i] << 3) >> 3` (p12 f): the IR has `T16 <-- T14 SBFX #512` between the shifts, the narrow attempt fails at vectorize.c:1603 and the int-lane attempt is correct.  No program reaches line 1129 with a narrowed value.

**Open.**  The `bs` form (a shifted second operand of an ADD etc., right shift) always meets `v.pend == 0` since v2 comes fresh from `vz_val`: S_NONE, the loop refused or widened.  Only an explicit SHL op leaves a pending value in a symbol.

## `vz_vars`

- hash: cb0ba39459
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Classifies the body's variables: `z->locals` the ones first named there by a write and named nowhere else (plain, not address-taken or volatile), `z->acc` the one other variable the body writes after reading it (the reduction); 0 when there is a second one, or more than 32 names, or 8 locals.

**Needs.**
1. The operands other than the definition are reads; for a STORE to a variable slot 0 is the write itself, not a read.
2. A variable read before any write in the body (in linear order) is not local; when the body then writes it, it is the reduction, and one only.
3. The induction variables and i are neither.
4. A local is first named by a write, is a plain variable, and is named by no instruction outside the body (any operand, including its address).
5. A variable the body reads but never writes (the bound, invariants) is left to `vz_invariant`.

**Checked by.**
1. lines 1726-1730 (`w == 0 && vr == dv`).
2. lines 1732-1734, 1745-1754.
3. lines 1730, 1742-1743.
4. lines 1742 (`vz_is_local`, `vz_plain_var`), 1761-1766.
5. line 1739 (only marked seen).

**Tried.**  p03-p14: loops with a body-local temp, a reduction (`s +=`, `^=`, `*=`, p14), a bound or a reduction variable written in the body by `n--` (refused at vectorize.c:1282 by vz_walk), `s = s * 2 + a[i]` (refused 1502): agree with gcc, the last two stay scalar.  A store through a pointer parameter is refused by `vz_walk` 1408, so no write to the reduction or to i escapes the names.

**Open.**  Linear order stands for "on every path" only because a variable read on a path that does not write it is undefined or named outside the body; `vz_def_val` 2.  Not shown false.

## `vz_size`

- hash: c03ab39c6b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The byte size of a lane type (double 8, char 1, short 2, else 4).

**Needs.**  none beyond the types.

**Checked by.**  line 1776.

**Open.**  nothing.

## `vz_checks`

- hash: b8fbdebb9b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Builds the run-time overlap checks between every store and every other access of the loop, skipping the pairs that are safe without one: the same element of the same base in the same iteration, a load d elements ahead of the store when it comes first or d >= lanes, a load d <= -lanes behind, a store pair met before; 0 when more than 8 checks are needed.

**Needs.**
1. The same argument and the same offset and size mean the same element in every iteration (stride-1 accesses of one base: `vz_access_m`).
2. A load d > 0 elements ahead of the store is safe without a check when the load node comes before the store node (the vector loop reads the whole group before it writes) or d >= lanes; d <= -lanes reads what an earlier group wrote whole; every other distance gets a check.
3. Two different bases always get a check, whatever their offsets (they may be the same array).
4. A VN_LOAD_UNI (one element each iteration) is checked against every store, even at offset 0.
5. A store pair is made once (from the earlier store).
6. Equal checks are made once; the table's end refuses the loop.

**Checked by.**
1. line 1793; `vz_access_m` 798, 813 (stride), `vz_arg` 599-610 (one argument per object).
2. lines 1795-1804; node order is walk order (`vz_node` appends).
3. line 1791 (`A->arg == S->arg` in 1793, 1795).
4. line 1793 (`A->kind != VN_LOAD_UNI`).
5. lines 1806-1807.
6. lines 1814-1819.

**Tried.**  p08: `a[i] = a[i + 2]`, `a[i + 4] = a[i]` (refused: check), `a[i] = a[i + 4] + 1`, two stores a load ahead, a function called with the same array twice (`c5(a, a, 40)`: checked, scalar), `a[i] = a[i] + a[i + 1]` in place (checked): all agree with gcc.  Two symbols for one object get two arguments and a check.

**Open.**  nothing.

## `vz_place_args`

- hash: 1f1cdf088f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Reorders the vector call's arguments (i, bound, the bases, the int values, the FP values) into their SysV places (rdi, rsi, rdx, rcx, r8, r9; xmm0-7; then the stack, 8 bytes each), permutes the nodes' and checks' argument indices; 0 when a base lands on the stack.

**Needs.**
1. Every argument from 2 on is placed exactly once (base; not base and not FP; not base and FP).
2. i and bound are GPR arguments; the bases follow them, so at most 4 fit in the registers and the rest is refused.
3. A value past the registers is read from the stack slot in the call's order (integer and FP arguments share the stack area in argument order).
4. `perm` maps old index to new for every node and check.

**Checked by.**
1. lines 1834-1840.
2. lines 1833, 1849, 1851, 1855-1856.
3. lines 1852, 1858: NOTHING here for the emitter's side (the call emitter reads `arg_stk` in index order).
4. lines 1846, 1862-1868.

**Tried.**  p09: 15 arguments with 10 floats (2 on the stack) and an int after them, and a loop on 6 arrays (refused: 2322, the bases do not fit): agree with gcc.  An int value past the registers (13 ints: `TCC_VL_MAX_ARGS` 16 reached at vectorize.c:1394): refused.

**Open.**  nothing.

## `vz_operands`

- hash: 76dfb5da3a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The value operands of node n (-1: none): a and b for binary, compare, ANDN and select (its mask as the third), a for negation, conversion and store.

**Needs.**  none beyond the node kinds (every kind with operands is listed; `vz_node` 662-682 agrees).

**Checked by.**  lines 1876-1879.

**Open.**  nothing.

## `vz_quad`

- hash: cd58caced8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  A fresh quad for op with dest, src1, src2 pooled in that order when the op has them, a fresh original index.

**Needs.**  none beyond the types.

**Checked by.**  lines 2044-2060.

**Open.**  nothing.

## `vz_new_temp`

- hash: 674bfe5ece
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  A fresh temp vreg, marked 64-bit when its btype is INT64.

**Needs.**  none beyond the types (the callers pass INT32, INT64, or the cloned dest's btype).

**Checked by.**  lines 2067-2069.

**Open.**  nothing.

## `vz_need`

- hash: 7ffda42180
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks scalar e and, recursively, the scalars its instruction reads as needed.

**Needs.**  none beyond the types (a scalar's sources are scalars made before it, no cycle).

**Checked by.**  lines 2075-2079; `vz_scalar` (the sources come from values met earlier in the walk).

**Open.**  nothing.

## `vz_clone_scalars`

- hash: 72394f49b8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Copies the needed scalars' instructions, in order, into fresh temps before the loop, each source that is a scalar replaced by its clone's temp, any other source kept as the invariant operand; -1 when more than `max`.

**Needs.**
1. The needed scalars' sources are needed too and come earlier in the array (a scalar reads scalars made before it), so each clone reads clones already made.
2. The other sources are invariant (defined outside the body, not volatile): their operands are valid before the loop.
3. The sources exist in the instruction's src1 / src2 slots (the ops `vz_uni_op` makes scalars of all have src1).
4. A cloned instruction executed under a predicate or in a loop of no iteration does no harm: the ops are ADD, SUB, MUL, AND, OR, XOR, SHL, SAR, SHR, ASSIGN, ZEXT on ints; no division, no memory.
5. The clone's sources carry the right btype: `irop_make_vreg(clone, s[j].btype)` with s[j] the recorded VzVal's operand.

**Checked by.**
1. `vz_need` 2077-2079; `vz_scalar` 464-477 (a scalar is made from values, so from earlier scalars); NOTHING for the order itself, which follows from that.
2. `vz_invariant` 308-330, `vz_val` 433; `vz_scalar` 452-453 (`v1.off` / `v2.off` zero).
3. `vz_walk` 1308, 1421, 1548, 1560 (the callers); `vz_uni_op` 523-533 (the ops).
4. NOTHING: by the list of ops in `vz_uni_op` 527-540 (a shift by a count past the width is folded to 0 only when both operands are immediate; else the CPU's result, the same as in the scalar loop).
5. line 2102: NOTHING for the btype: a scalar-valued VzVal's `op` is zeroed (`vz_scal_val` 553-558), so its btype reads INT32 whatever the scalar's type.

**Tried.**  For 5, the smallest program where it matters: two int lanes loops whose body multiplies by an INT64 chain: `a[i] = b[i] + (int)(((row >> 1) * 3) >> 1)` with `row` long long, and `+ (int)((row + col) * (row - col))`: vectorized by x86_64-tcc -O2 (x86 run of the t13 forms), output as gcc; the source btype of an INT64 temp does not change the code.  p06: `b[i] * (row + 1) * (row * 4)` in int: agrees.

**Open.**  5 stays unchecked by a line; the backend may come to read the btype of a source operand (a 64-bit shift or multiply chosen by it).  Not a defect today.

## `vz_skip_nops`

- hash: f243537421
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The first instruction at or after k in direction step that is not a NOP, or the index past the function.

**Needs.**  none beyond the types.

**Checked by.**  line 2114.

**Open.**  nothing.  (The bottom-tested shape this helps to find is the one of the open report `vectorize-dowhile-skips-first-iteration.md`; its missing condition is in the driver's exit test, not here.)

## `vz_no_side_entry`

- hash: 26ca0d7d1e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether no jump of the function from outside [lo, hi] lands inside it after lo.

**Needs.**
1. Every way into the body is a JUMP or a JUMPIF of the function, or the fall-through into lo; an indirect entry (address-taken label, asm goto, switch table, computed goto) is refused before by the driver.
2. A jump inside the body to an instruction of the body is the body's own (a back-edge inside is refused by `vz_walk`: t <= k).

**Checked by.**
1. lines 2127-2131; `tcc_ir_opt_x86_vectorize` 2328-2329 (label addresses, asm goto, inline asm, switch tables), `vz_only_backedge` 2146.
2. `vz_walk` 1174-1175.

**Tried.**  p08 g1: a `goto` from before the loop into the body (`if (skip) goto in;`): the loop is not vectorized at all (the label inside keeps it from being a candidate); agrees.

**Open.**  nothing.

## `vz_only_backedge`

- hash: 1f7cd96705
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether no jump from outside [h, j] lands on the header h, and the function has no indirect jump or switch table anywhere.

**Needs.**
1. The only entries to the header are from before it (fall-through or a jump to h from outside) — hmm, a jump to h from outside [h, j] is an entry in the middle of the loop's iterations with the variables as the caller left them: refused; the entries from before h are the fall-through only when h is also the first instruction of the loop.
2. An indirect jump anywhere may land on h: refused.

**Checked by.**
1. lines 2139-2145.
2. lines 2146-2147.

**Tried.**  p08 g1 (the goto into the body): not vectorized; p03-p14 loops with one back-edge vectorized and agree.

**Open.**  nothing.

## `vz_int_lanes`

- hash: 9996af4689
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Chooses the int lanes of the loop from the btypes of its element accesses: int lanes over narrow memory (widen) when char or short memory meets int memory, the other narrow kind, or the narrow lanes failed before; char or short lanes when all the accesses are of that kind; else int lanes.  Always returns 1.

**Needs.**
1. The element accesses of the body are the LOAD through an address, LOAD_INDEXED, STORE and STORE_INDEXED instructions; their btype is the loaded / stored operand's.
2. When no narrow access is seen the lanes are int and memory is read in the lane's own size (widen 0); an access of a narrow btype through an ALU operand (vz_deref) is then refused by `vz_elem_type` (-1).
3. `z->widen` and `z->itype` are what `vz_elem_type` and `vz_msize` read: widen 1 makes every narrow element VL_I32 with a memory size; widen 0 with narrow lanes makes any other element -1.

**Checked by.**
1. lines 2164-2185; the same operands `vz_walk` 1297, 1327, 1374, 1381 read.
2. lines 2188-2195 (widen set only with a narrow access); `vz_elem_type` 741-748, `vz_deref` 869-872.
3. `vz_elem_type` 741, 744; `vz_msize` 762-764.

**Tried.**  p05, p10, p11, p12, p14: char-only (narrow attempt, then int lanes when the walk refuses), short with int, unsigned char with signed char, a char store with an int reduction: agree with gcc.  For 2: a loop whose only int memory read is an ALU operand and whose store is char was not produced by the front end.

**Open.**  The header comment "the loop [lo, hi] with i and bound: a descriptor, or 0" is stale: the function returns 1 always and the unused `bt` variable is left.

## `vz_arg`

- hash: fb6f5f74ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Returns the `__tcc_vloop` argument index (>= 2) for a uniform value or address base, reusing an equal one or, for two addresses in one frame object or on one symbol, an existing base plus `*delta`; -1 when all 16 are used.

**Needs.**
1. A reused argument holds the same value as `v` at the call: same clone, or same operand with nothing writing it in between.
2. The reused argument has the same register class and enough width for every user (int/float/double, 64-bit address).
3. Changing `o.btype` to INT64 for an address does not change which slot or symbol the operand names.
4. Two frame addresses share only if their distance is the same in the final layout (one object, moved whole).
5. Two symbol addresses share only if they differ by exactly the addend difference at run time (same sym, same kind of reference).
6. `*delta` has the right sign and the caller keeps it in the access offset without truncation.
7. An argument used as an address is marked `base`, so it gets a register.
8. Running out of arguments is reported, not overflowed.
9. Distinct arguments that name the same memory (alias symbols, pointers) are still checked for overlap.

**Checked by.**
1. vectorize.c: vz_invariant (operand not written in the loop, no address-taken variable); vz_arg:588-590; the equality of clones is vectorize.c: vz_scalar.
2. vz_same_op:335-336 (btype), vz_arg:619; vectorize.c: vz_base_ok, vz_vec. For `scal >= 0` (590) nothing in vz_arg: relies on one scalar having one btype.
3. NOTHING (584): relies on no address base being a STRUCT-btype STACKOFF/SYMREF (there u.imm32 is not the offset or pool index).
4. vz_arg:597-598, vectorize.c: vz_same_object (566 for a relaid frame). That frame records of different objects never overlap (sibling scopes): NOTHING seen here.
5. vz_arg:595, 603-606.
6. vz_arg:600, 608; vectorize.c: vz_access_m (808-809, 828-829).
7. vz_arg:592, 595 (`a->base` required), 618.
8. vz_arg:613; vectorize.c: vz_place_args (base past the registers).
9. vectorize.c: vz_checks (a pair with different `arg` gets a run-time check).

**Tried.**
- 3: `((int *)&w)[i]` on struct locals: loops rejected (LEA), path not reached.
- 4 (records): sibling-scope `big[]` then `p[]`, `q[]`, also through inlined helpers: same.
- 1, 2: int/float/double invariants, char lanes with char and int invariants: same.
- 4, 5, 6: 2-D stack arrays and global struct members with distances +-1, +3, +5: same.
- 9: alias of an initialised global with a carried dependence: same. b2.c (alias `al` of the tentative `int g[200];`) is `o0`: known report alias-of-tentative-variable-is-a-new-object.md (the alias becomes a separate COMMON object; with `int g[200] = {1};` tcc -O0/-O1 match the hosts).

**Open.**
- Verification rerun (fsec/r1.verdicts) measured lines for every program: together they ran 28 of 29 lines; only 589 (the `scal >= 0` clone reuse) never ran.
- The delta paths are inferred from TCC_VZ_DEBUG argument counts (two arrays, one base), not from line counts.
- Whether the front end can give two live objects overlapping frame records was not established.
- Many-argument case (c.c f_many) did not vectorize (rejected at vectorize.c:2322), so the full-argument return at 613-614 was not exercised by it.
- Met known report alias-of-tentative-variable-is-a-new-object.md (wrong at -O0 too); not new.

## `vz_node`

- hash: 33fbe76df5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Appends a vector-loop node (or returns an equal leaf), fixes the loop's lane count from the first non-store node and sets `uni`; -1 when the table is full or the lane count differs.

**Needs.**
1. The node table is not overrun, and no caller uses a -1 result as an index.
2. The operand indices a / b of BIN, NEG, CVT, CMP, ANDN are real nodes (b < 0 only for a BIN shift by a constant).
3. All lanes of one loop have the same count, stores included.
4. A reused leaf has the same value as the one asked for: every distinguishing field is compared.
5. A reused or hoisted LOAD_UNI reads memory that no store of the loop changes.
6. `uni` is set only for a value that is the same in every iteration.
7. A uniform load computed before the loop is one the scalar loop would perform too.
8. kind / type / op / arg / a / b / imm fit their fields in TCCVNode.

**Checked by.**
1. 635; callers test < 0 (702 through vz_vec's callers, 876, 911, 915-916, 962, 1003, 1054, 1292, 1357, 1410, 1461, 1611-1614, 1898).
2. Callers: vectorize.c `vz_vec`, `vz_xop` (905, 911, 916), `vz_pred_mask` (959-962), `vz_pred_join` (1000), `vz_def_val` (1051), `vz_cond_mask`, `vz_walk` (a < 0 / b < 0 tests before each call).
3. 639; a store is exempt, but its value comes from `vz_vec`, which only gives a node of the store's type (707).
4. 648. `a` is not compared; every leaf caller passes -1. `b` (load signedness) and `op` (memory size) are compared.
5. vectorize.c `vz_checks` (1790-1818): a LOAD_UNI is always range-checked at run time against each store.
6. 664-678, and 1057 for SEL. IOTA and LOAD stay 0.
7. vectorize.c `vz_walk` predicated-load rule (1668-1691); x86_64-gen.c `x86_emit_vloop` computes uniforms only after the `jl` skip and the alias checks.
8. TCC_VL_MAX_ARGS 16, TCC_VL_MAX_NODES 48 (vloop.h); op is 0, a size, or an ALU TccIrOp.

**Tried.** No condition is NOTHING. Run anyway, 5 programs, no difference: widened signed / unsigned char and short LOAD_UNI at one address, IOTA with offsets equal to the lane count (char / short lanes too), 0.0 / -0.0 constants, uniform and varying NEG / CVT, predicated selects, stores aliasing uniform loads.

**Open.**
- Verification rerun (fsec/r1.verdicts) measured lines for every program: c.c and e.c ran all 33 lines; a.c / b.c missed 672-675, d.c missed 676-679. All "same". For out/d.c, TCC_VZ_DEBUG=2 on the tree's x86_64-tcc (older than the judge's build) shows NEG and CVT nodes.
- A full table (635) was not reached: the large loops were rejected later, at vectorize.c:2322. That test also precedes leaf reuse, which only loses a vectorization.
- Line numbers in 1 and 2 are the call sites' tests as read; `vz_nshl` / `vz_nshr` and the reduction path were not read.

## `vz_regs`

- hash: 16e723c8d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Gives every value node of the vector loop an xmm in 0..12 (plus `red_reg`, and the `iota_step` constant) so that
no value is overwritten while still to be read; returns 0 when registers or node slots do not suffice.

**Needs.**
1. No register is one of the emitter's temporaries xmm13-15.
2. Allocation walks the nodes in the emitter's order: all uni/IOTA nodes, then the loop nodes, each by index.
3. A value computed before the loop and read in it keeps its register for the whole loop.
4. IOTAs, the iota step and the reduction accumulator are never reused (they are loop-carried).
5. The reduced node's register survives to the end of the group.
6. An FP argument's xmm is not taken before its SPLAT has read it.
7. An FP argument has at most one SPLAT node (it is broadcast in place).
8. An unread FP argument's register is released only if nothing live in the loop took it meanwhile.
9. A loop value is freed only at its last reader, once (equal operands), VN_SEL's mask included.
10. A result that shares an operand's register is emitted correctly with that aliasing.
11. A node read by nothing does not keep a register, and its write destroys no live value.

**Checked by.**
1. 1932-1935.
2. 1943-1947 and 1984-1989; `x86_64-gen.c: x86_emit_vloop` (uni/IOTA pass) and `vx_group` use the same two filters.
3. 1915, tested at 1961, 1964, 1973, 1978; loop frees exclude uni (1987).
4. 1917-1923, 1940-1941; 1987 excludes IOTA; the step CONST is uni and loop_live.
5. 1921 (`last = nnodes`, never equals k).
6. 1924-1926 (all FP argument registers busy before the first take).
7. `vectorize.c: vz_node` 644-649 (leaf reuse) and `vz_vec` (S_UNI lane type must match the value's type).
8. 1971-1981.
9. 1958-1961, 2004-2007, 2019 (`b != a`), `vz_operands` 1879.
10. 2018-2027 (only `a` is taken over; `b` freed after); 1997-2010 with `x86_64-gen.c: vx_node` computing CMP / ANDN /
    SEL in the temporaries; `vx_bin` handles d == a.
11. 1964-1965, 2012-2013, 2028-2029: freed only after being taken, so it was free when written.

**Tried.**  No NOTHING. Attacked anyway, all "same" in x86_64 mode: up to 10 FP arguments in and past registers, unused FP
arguments, uniform chains, reductions over IOTA and uniform values, if-converted selects, dead values, int/float mixes,
random expression bodies (a, b, c, d, r1-r6 .c in out/). Together they ran all 85 lines of the function.

**Open.**  Emitter helpers outside this function (`vx_const`, `vx_broadcast`) were assumed to write only their target
and temporaries; not read. Narrow lanes (I8/I16) under high register pressure were barely exercised. It was not
measured how many functions of each program were vectorized with the intended register pressure.

## `tcc_vloop_get`

- hash: f0fb20aadb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns loop idx of the vectorizer table, or NULL out of range.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_var_vr`

- hash: e196bde342
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the vreg of an operand that is a VAR read as a value (plain vreg or lval slot), else -1.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_varlike`

- hash: 9512f9772a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same as vz_var_vr but also accepts PARAM vregs.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_plain_var`

- hash: abfbe6a1ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the vreg's interval is neither address-taken nor volatile.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_plain_int_var`

- hash: 8d9e146c7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain VAR operand of int32 type that is not float/llong/complex.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_def`

- hash: 285b6127ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Vreg defined by a dest operand: VAR in either form, or a plain temp/param vreg; else -1.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_qdef`

- hash: 7ace80ab1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Vreg that q writes: store to a var/param slot itself, or dest of a has_dest op other than STORE_INDEXED/STORE_POSTINC; else -1.

**Needs.**
1. every op that writes a variable is reported (no write missed).
2. a store through a pointer is not reported as a write of the pointer.

**Checked by.**
1. vectorize.c:256-265 (STORE via vz_varlike; has_dest ops via vz_def). Gap: LOAD_POSTINC/STORE_POSTINC also write their pointer var but are -1/dest only; those ops are made by the ARM backend (ssa_opt_arm.c) after the x86 vectorizer, so not reachable there.
2. vectorize.c:256-260 (varlike only for the slot form, is_lval STACKOFF).

**Tried.**  a1.c, a2.c: bound/accumulator modified in loop (VAR and stack PARAM), all agree; lines 259-260 ran in a2 only partly (judge showed them not reached).

**Open.**  Whether an x86 pipeline ever sees POSTINC before vectorize; not proven unreachable by test.

## `vz_slot`

- hash: 23fd6f28a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand slot w (0..3) of q, or none when the op lacks it.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_names`

- hash: ed82fb1072
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when any operand slot of q names vreg vr.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_is_local`

- hash: ae71265078
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear membership test in z->locals.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_invariant`

- hash: ebc6ea01a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when operand o cannot change within [lo,hi]: immediate/address, or a plain var/temp vreg with no def there (not iv/acc).

**Needs.**
1. a var/param is not address-taken or volatile.
2. no instruction in [lo,hi] defines it (via vz_qdef).
3. an lval memory operand (global, deref) is never invariant.
4. the loop-defined iv/acc are excluded.

**Checked by.**
1. vectorize.c:325 (vz_plain_var).
2. vectorize.c:327-329 (vz_qdef scan), see vz_qdef gap.
3. vectorize.c:317-320 (returns !is_lval / rejects lval VREG).
4. vectorize.c:323.

**Tried.**  a1.c: bound n and var t decremented conditionally in loop; a2.c: stack-passed param n changed, m += 2; all matched hosts.

**Open.**  Defs outside [lo,hi] that run between iterations (nested/side exits) not explored.

## `vz_same_op`

- hash: 8cfc1688d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when two operands are identical in tag, lval, vreg, btype and value (imm, stack offset, symbol).

**Needs.**
1. equal operands denote equal values at both uses (callers must ensure the vreg is not redefined between).
2. unknown tags (IMM64, F32...) compare unequal.

**Checked by.**
1. NOTHING in this function; callers (vz scalar CSE, vectorize.c:464-470) only compare after scalar ids.
2. vectorize.c:348-349 default return 0.

**Tried.**  a2.c g3: repeated expressions with equal constants (vz_same_op ran, same).

**Open.**  SYMREF compares only imm32 (pool index/addend?); not verified whether a distinct symbol can share it.

## `vz_find`

- hash: aed6d934f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of a symbol-table entry by vreg.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_set`

- hash: ce9b274a64
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binds a temp (single def) or a body-local var vr to value v in the symbol table.

**Needs.**
1. a temp is bound once only.
2. a VAR only when it is a body-local.
3. the table is not overflowed.

**Checked by.**
1. vectorize.c:372 (s non-null rejects).
2. vectorize.c:367-370.
3. vectorize.c:376.

**Tried.**  a1.c, a2.c: all 12 lines ran, same.

**Open.**  Table-full path (VZ_MAX_SYMS) not exercised.

## `vz_mk`

- hash: 9d765f5ce2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Zeroed VzVal of the given kind with node/scal = -1.

**Needs.**  none beyond the types

**Checked by.**  none (trivial)

**Tried.**  nothing (trivial)

**Open.**  nothing

## `vz_ivx`

- hash: 2184b2b8a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of vr in z->ivs (pointer / count-down induction variables), or -1.
**Needs.**  none beyond the types (vr < 0 answers -1; z->nivs bounds the scan).
**Checked by.**  line 398-399.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_val`

- hash: dd1cf193f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies operand o as none / pointer induction var (S_PIV, with its step) / the loop counter (S_IV) / a body local's or temp's symbol / a loop-invariant uniform / S_NONE.
**Needs.**
1. A variable in ivs is only S_PIV when read as itself (vz_varlike: plain vreg or its slot lval).
2. After the counter's increment, reads of it are unusable (S_NONE).
3. A uniform is not written anywhere in [lo, hi] and not address-taken/volatile.
4. A uniform keeps the operand's btype in v.bt.
**Checked by.**  1: line 410 via vz_varlike; 2: line 421; 3: vz_invariant (327-329, 325); 4: line 437 (taken from o as written).
**Tried.**  a2, a3, a4 (invariant params, folded constants): outputs agree at all levels.
**Open.**  Whether S_PIV `off` (step only when inc already executed) is right for a read between the increment and a later use was not probed; vz_invariant and the callers' VZ_FAIL logic were not re-reviewed.

## `vz_uni_imm`

- hash: f43d4e9d14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when v is a plain uniform immediate (no scalar slot, no offset).
**Needs.**  none beyond the types.
**Checked by.**  line 445.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_scalar`

- hash: c274f62a94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of an existing or new hoisted scalar computation equal to instruction k on uniform v1 [, v2], or -1.
**Needs.**
1. Operands carry no offset.
2. A reused entry has the same op, same source scalars, same dest btype and the same non-scalar source operands.
3. Sources equal in sign interpretation (is_unsigned of a source vreg) when the op's meaning depends on it (ASSIGN/ZEXT widening).
4. Table capacity.
**Checked by.**  1: line 456; 2: 464-470; 3: NOTHING for VREG sources (vz_same_op returns 1 for VREG without comparing is_unsigned; IMM32 compares it); 4: 473.
**Tried.**  3: a2.c f (same invariant param read as (long long)x and (unsigned long long)(unsigned)x): agrees. The frontend appears to use distinct ops (ZEXT) or fold the extension so the key never collides; no collision found.
**Open.**  Same vreg read signed and unsigned in two ASSIGN-widen instructions of one body, if some path emits ASSIGN with is_unsigned on the source.

## `vz_imm_value`

- hash: 94f1854e41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads an immediate INT32 (extended by its is_unsigned) or INT64 operand as an int64; 0 for anything else.
**Needs.**
1. Only non-lval immediates of INT32/INT64 btype.
2. Extension follows the operand's signedness.
**Checked by.**  1: lines 488, 490, 492, 495; 2: line 493.
**Tried.**  a3, a4 ran it (6 of 6 lines): agree.
**Open.**  Folded results made by vz_uni_op carry no is_unsigned flag (irop_make_imm32 sets 0), so a later read of an unsigned result >= 2^31 sign-extends; no program showed a difference.

## `vz_uni_op`

- hash: 238e93f48b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Evaluates instruction k on uniform operands: folds immediate-only ASSIGN/ZEXT/ADD/SUB/MUL/AND/OR/XOR/shifts to a new immediate, else defers to a hoisted scalar.
**Needs.**
1. Shift counts in range for the width, otherwise no fold.
2. 32-bit results wrap to int32; arithmetic done unsigned so no host UB.
3. Source extension honours signedness / ZEXT source width.
4. Result immediate keeps dest signedness.
5. Dest btype is INT32 or INT64.
**Checked by.**  1: ok_shift 513; 2: 519-521, 531; 3: 493 (vz_imm_value), 518; 4: NOTHING (irop_make_imm32 / irop_make_i64 at 536-537 drop is_unsigned); 5: 511.
**Tried.**  4: a3.c, a4.c f/g (unsigned folded values >= 2^31 widened to long long and shifted right; lines 513-531 ran): all agree; the consumers appear to take the width from btype/ZEXT so the missing flag did not matter.
**Open.**  An unsigned 32-bit fold result later widened by plain ASSIGN (not ZEXT) with is_unsigned only on the operand.

## `vz_scal_val`

- hash: 49a2829d92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a uniform value referring to hoisted scalar e with btype bt.
**Needs.**  none beyond the types.
**Checked by.**  n/a.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_fp_kind`

- hash: ec258ca697
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 for float32, 2 for float64, 0 otherwise.
**Needs.**  none beyond the types.
**Checked by.**  n/a.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_same_object`

- hash: 2ec79ffaeb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when frame offsets x and y both lie inside one frame object, so their distance survives frame layout.
**Needs.**
1. Frame layout not yet rearranged (frame_relaid false).
2. Both offsets inside the same [start, start+size).
**Checked by.**  1: line 566; 2: 571.
**Tried.**  a4.c h (two arrays in one struct): not reached (the struct member addresses are LEAs, the loop is refused). Added in verification: out/v3.c (rows m[0] and m[1] of a local `int m[2][16]` as two stack-offset bases in one loop): same, all 5 lines ran; out/v1.c, v2.c (local arrays, struct members, pointers into one array) did not reach it.
**Open.**  Whether an array of a struct local split into scalar-replaced slots stays one object.

## `vz_lanes_of`

- hash: 6dcd4b11fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lane count of a vector type (F64 2, I8 16, I16 8, else 4).
**Needs.**  none beyond the types.
**Checked by.**  n/a.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_narrow`

- hash: db0660a486
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the 8- and 16-bit lane types.
**Needs.**  none beyond the types.
**Checked by.**  n/a.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_vtype_bt`

- hash: df8e7ac8e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The btype of a wide lane type (I32, F32, else F64).
**Needs.**  none beyond the types (the else arm assumes callers never pass narrow types: vz_vec only calls it when !vz_narrow(type)).
**Checked by.**  vectorize.c: vz_vec line 717.
**Tried.**  trivial.
**Open.**  nothing.

## `vz_vec`

- hash: f98e804347
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes value v a vector node of the given lane type (iota, const, splat, or the existing node), or -1.
**Needs.**
1. An S_VEC value has exactly this lane type.
2. The counter as iota only in the loop's int type.
3. A uniform has no offset and a btype fitting the lane (narrow lanes take any int's low bits).
4. Immediate bits: low 32 bits for int/float lanes, 64 for F64.
5. A pending narrow shift yields 0 for amount >= lane width.
6. A scalar/register uniform is made an argument.
**Checked by.**  1: 707; 2: 710; 3: 717-719; 4: 722-723; 5: 697-702; 6: 726-730.
**Tried.**  a1-a4 (int and wide uniforms, splat of invariants): agree; the pend (697-702) and F64-const branches (722) did not run.
**Open.**  The narrow pend path and F64 immediate path were not reached; a narrow-lane uni imm with btype INT8/INT16 uses imm32 low bits, unchecked.

## `vz_elem_type`

- hash: 8b48371a8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lane type for a memory element of btype given the loop's mode (widen, narrow, wide), or -1.
**Needs.**
1. Narrow elements accepted only when widen or the loop's lanes match their width.
2. Wide loops take only INT32/F32/F64 elements.
**Checked by.**  1: 741, 743-744; 2: 745-748.
**Tried.**  a1-a4 ran lines 741-743, 745; narrow line 744 not reached.
**Open.**  Unsigned/signed element extension is left to the caller (vz_deref / vz_msize).

## `vz_int_bt`

- hash: 2a5e73484c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when btype is a value type in the loop's int lanes (INT32, or INT8/INT16 in a narrow or widening loop).
**Needs.**  none beyond the types.
**Checked by.**  n/a (predicate, "no" is safe).
**Tried.**  trivial.
**Open.**  nothing.

## `vz_read_of`

- hash: 4344aaaa11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the operand that reads variable vr (t itself if it is vr, or the source of the ASSIGN/LOAD that defines temp t), else none.

**Needs.**
1. a temp t really holds vr's value at the use (the read precedes the write of vr)
2. the read's type equals t's type

**Checked by.**
1. vz_add_iv: vr is written once in [a,b] and the temp is single-def, so the read before the ADD is the old value (not re-checked here; the first defining ASSIGN/LOAD in [a,b] is taken)
2. line 2212 (x.btype == t.btype)

**Tried.**  increment of a pointer / counter through a temp (p++, n--, k += 4, m--) at int8/int16/int32/int64 widths; all same (judge p1, p2, p3, c_*).

**Open.**  Position of the read relative to the write is not tested here; a temp redefined twice in [a,b] was not constructed.

## `vz_add_iv`

- hash: 681f6719d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Accepts vr as an induction variable when it is written once in [a,b] as its own value +/- an immediate (directly or through a temp), and records step, width and the write to redo after the vector call.

**Needs.**
1. exactly one write of vr in [a,b], not volatile / addrtaken
2. the write is x +- c with c immediate, no barrel shift, x a read of vr itself
3. room in ivs (4)
4. the write is unconditional in the body
5. a 64-bit variable's step is handled as a pointer step

**Checked by.**
1. lines 2224-2231
2. 2237-2261 (vz_read_of)
3. 2231
4. NOTHING here: vz_only_backedge / vz_no_side_entry in the caller, and the walk (not read)
5. caller (vz_find_ivs 2291) rejects ptr steps that are not 1,2,4,8

**Tried.**  conditional increment (if (c) p++), double increment, read after increment, long k += 4 and int m-- read in the body, signed/unsigned narrow counters: all same.

**Open.**  Condition 4 relies on code outside the group; no program found a break.

## `vz_find_ivs`

- hash: aca89ee320
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Registers every non-local variable the body writes as an induction variable (pointer: step 1,2,4,8 forward; counter: -1), returning 0 if one has another step.

**Needs.**
1. every written VAR/PARAM that is not local or the reduction is an iv or refused
2. pointer steps positive power of two <= 8; non-pointers step exactly -1
3. the counter is non-pointer even when 64-bit
4. inc is set for header writes (k < lo)

**Checked by.**
1. line 2285-2287 (a refused write is skipped as local/reduction, vz_vars decides later)
2. line 2291
3. line 2288-2289
4. line 2293

**Tried.**  mixes of pointer, long, int ivs in one loop (p2, p3): same.

**Open.**  A refused variable written once that is neither local nor the reduction is left to vz_vars; not constructed further.

## `vz_analyze`

- hash: 84f01210f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the checks and the walk for one candidate loop and returns 1 only if it is vectorizable (lanes, bound invariance, a memory access or reduction, checks, argument and register placement).

**Needs.**
1. variables classified; lane type chosen
2. bound invariant and 32-bit for LT, invariant for PTR
3. the walk succeeded
4. worth it, trip count at least one vector
5. aliasing checks, argument slots, xmm registers fit

**Checked by.**
1. 2302  2. 2306-2309  3. 2310  4. 2316-2320  5. 2321

**Tried.**  trivial-looking driver; exercised through p1-p3 (14 of 20 lines).

**Open.**  The do-while report vectorize-dowhile-skips-first-iteration.md concerns the caller, not this function.
