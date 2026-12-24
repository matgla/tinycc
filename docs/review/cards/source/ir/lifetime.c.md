# source/ir/lifetime.c

## `lt_instr`

- hash: 6fa2937399
- status: draft
- report: borrow-chain-call.md, borrow-into-local-struct-member.md, inline-drop-message-differs.md, paramaccess-offset-local-write.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: reports

**Says.**  Transfers one IR instruction into the lifetime checker's state: reports null/owner/read-only/-Wparam-access faults it sees, and updates moves, borrows, null bits, member paths and temp aliases.

**Needs.**
1. A move (call with owned/drop param, return of owned, store into owned memory, owned = owned) marks the source moved or freed, and a later use or second free is reported.
2. A variable or temp given a pointer into an owner (copy, offset, borrowing call result) records the owner, so a use after the owner's free is reported.
3. A borrowing call's result borrows from the owners of its arguments, also when an argument is itself a borrow.
4. A store of a pointer into a member path sets the member's null/owned state, and a member that borrows records its owner.
5. A null or maybe value given to a non-`?` variable, member, global or nonnull parameter is reported.
6. An owned variable assigned again while still owning is a leak; a handle behaves the same.
7. An out/inout parameter's target read/written, address passed on, or written deeper is recorded for -Wparam-access and for the out checks.
8. A read-only value written through, or handed to a parameter that may write, is reported.
9. The result is the same at every -O level (an inlined body binds its parameters by assignment).
10. Arrays, indices, out parameters through calls, takes(p) results and tagged state stay consistent after a call or assignment forgets them.

**Checked by.**
1. 4572-4616 (move), 4631-4637, 5249-5262; use at 4640-4645.
2. 5198-5245 (lt_borrow_from) for variables; temps 4791-4980.
3. NOTHING for an argument that is a borrow (4421-4426 requires lt_owned); report borrow-chain-call.md.
4. 4653-4691 (null/owned state); borrow of the owner: NOTHING; report borrow-into-local-struct-member.md.
5. 4661, 4694-4709, 5182-5194, 4460-4490.
6. 5247 (lt_leak when assigned again); handles 5165 and 5263.
7. 4194-4218, 4336-4351, 4356-4397; offsets of an inout parameter assigned to a local: NOTHING for `q = p + k`; report paramaccess-offset-local-write.md.
8. 4220-4257, 5169-5180.
9. NOTHING for the move/free wording of an inlined `drop` callee (5257-5260 clears move_drop); report inline-drop-message-differs.md.
10. 4723-4749, 5043-5053, 5099-5140 (forget after assignment).

**Tried.**
- 1: loops, goto, switch, break/continue, early return, move(p), inlined and not: all reported (a1-a5, b3-b7, h2-h4, i1-i4).
- 2: copy, `p + 1`, `&p[2]`, `r++` in a loop, `?:` join (g1-g4): reported.
- 4: struct locals with `{.p=..}`, `s->p` of inout, global struct member, two frees, move out (c1-c7): reported; a global's `g.p` after free only says "may be null" (b9), not tried further.
- 5, 6: `?` pointers, `if (!p || !q) return` (a real leak), handles open/close/double close/loop (b1, b2, e1-e6, h5-h7): correct.
- 7: out read before write, out not written on a path, `*r` not written on `return` (n1-n3): reported. `*r` of an out/inout owned target after free is the known docs/bugs/yasc-owned-target-of-parameter-not-followed.md (n4, not re-reported).
- 8: `q = k ? p : p + 1; *q = 0` with const p: reported (k6, k8).
- 9: -O0/-O1/-O2 over 14 programs: the same diagnostics except the inlined drop wording.
- No crash, hang or nondeterminism seen.

**Open.**  Not reviewed: lines 4750-4782 (predicate and status rows), 4827-4881 (xidx/index paths), 4962-5006 (global temps), 5010-5039 (vstat/clink) beyond reading; restrict (4527-4546), `takes`/status results (4590-4600, 5055-5071), tagged unions, and `-Wtainted-format` (not this function) were not run. Known bugs met: yasc-owned-target-of-parameter-not-followed.md. About 70 files in out/ (over the 40-program limit; most are one-line variants and all are readable), only the files named in the four reports are claimed defects.

## `tcc_ir_lifetime_check`

- hash: e813a063dc
- status: draft
- report: lifetime-global-temp-cap-silent.md, lifetime-context-budget-false-positive.md, lifetime-owned-member-slots-cap-64.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: reports

**Says.**  Driver of the -Wlifetime / yasc ownership check for one function: sets up the variable maps, global temps, borrow rows and
state vectors, runs the forward fixpoint over the CFG with path-condition contexts, then one reporting walk and the -Wparam-access checks.

**Needs.**
1. A function with nothing to follow returns early without losing a finding (6400).
2. Every tracked variable maps vreg -> slot; address-taken ones are untracked and said when owned.
3. Every temp that lives across blocks keeps its alias/owner state (global temps).
4. Every borrow of a view is followed or the loss is said (more than 8 owners).
5. Every owned member/struct slot is followed or the loss is said.
6. The fixpoint terminates and covers all feasible edges; unreached blocks are not reported.
7. Path conditions (contexts) keep correlated tests apart, or precision loss is not turned into findings.
8. The reporting walk gives the same findings at every -O level (runs on raw IR).
9. Arrays sized by nv/nextra stay consistent after the late growth (rows, links, status locals).
10. -Wparam-access inout/?out verdicts match the recorded io bits.

**Checked by.**
1. 6400-6405 (conditions include members, astores, calls).
2. 6567-6587 and 6606-6610 (untracked), warning at 6575.
3. NOTHING when more than 1024 (6729 caps silently).
4. 7040 (borrow = -2) and the "more than 8 owners" warning raised in the walk (seen in output).
5. NOTHING past 64 slots (lt_slot_items 1291, 1380, outside this function).
6. 7147-7184 (changed loop, reached[] set only by feasible edges 7175-7180).
7. NOTHING when nb > 8192 or nb*nv*ctxmax > budget (7127-7134).
8. Lifetime runs before optimisation; -O0 and -O2 compared on every program, always equal.
9. 7092-7116 (realloc of every c.nv-sized array, rebuild of out/scratch).
10. 7259-7289.

**Tried.**
3. out/gtemp_500.c reports, out/gtemp_520.c silent: report lifetime-global-temp-cap-silent.md.
5. out/slots_64.c reports, out/slots_70.c silent: report lifetime-owned-member-slots-cap-64.md.
7. out/ctx_4000.c clean, out/ctx_5000.c false positive: report lifetime-context-budget-false-positive.md.
Also run without defect: goto/loop/switch/do-while free and move shapes, 300 and 3000 owned locals (leak found), 100 and 1500 and 6000 padding ternaries then UAF (found), 1300 view variables from `k ? a : b` below the cap, 10 owners to one view (said "more than 8 owners").

**Open.**  Lines 6393-7400 read; helpers (lt_block, lt_ctx_merge, lt_sobj_prepare, lt_exit) only for their caps, not reviewed. The -Wparam-access block
(7259-7289) and the empty-body path (6419-6466) were read but not exercised. The status-local and null-test link tables (LT_MAX_STAT, LT_MAX_CLINK = 32) were not tried at their caps. Known bugs in docs/bugs (yasc-view-of-ended-block-accepted and others) not re-run.

## `tcc_ir_slot_check`

- hash: 23ff3534e3
- status: draft
- report: slot-ternary-address-join.md, slot-return-in-block-leak-missed.md, slot-address-to-variable-unfollowed.md, slot-touch-cap-wrong-loop-summary.md, slot-struct-move-out-leak.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Decides which local structs and arrays have their owned members and elements followed (a prepass over addresses, accesses and loops), then runs a forward dataflow over the CFG (sc_block) once silently and once reporting leaks, double frees, use after free and maybe-null for them.

**Needs.**
1. Every address of a followed local that reaches a call, a store or a variable is either followed through a callee that is known to keep it valid, or the local is untracked (and said).
2. A temp holding an address on several paths (ternary) escapes or follows every local it may hold, not the last one defined.
3. An address in src2 of a commutative ADD is treated like one in src1.
4. Each element's class (array base, element size, element 0) is right, so `a[i]`, `a[0]`, `a[i + 1]` share one class.
5. An index variable counts only while it is not written between the address computation and the use.
6. The `touch` list holds every access to a followed local, so a loop is summarised only when the array is reached at its index alone.
7. A loop is summarised as exact only when the step is the header's only back edge, i is written once, the exit is the header's test, the scope does not end inside, and the start is a constant.
8. The per-item arrays hold nslot plus vitems plus loop results plus ranges (capacity).
9. The scope end of every item (also of a vitem and a loop result) is its frame object's end.
10. Every way out of an item's scope (fall off, return, break, continue, goto) reports what it still owns.
11. A local struct read as a whole value (return, store, by-value argument) moves its owned items.
12. The dataflow reaches a fixed point (monotone join, each reached block revisited while something changed) and the reporting pass runs on that fixed point.
13. The buffers and the dataflow state are sized for the function and freed on every path.
14. An escape the check cannot follow is said once per local, so checking is never lost silently.

**Checked by.**
1. 12646-12662 (FUNCPARAMVAL only when `call->known` and the bit is set), 12714-12715 (else SC_ESCAPE). Silent for variables and stores, `say` stays 0 (12624): see report slot-address-to-variable-unfollowed.md.
2. NOTHING (12625-12629 keeps the last definition; sc_block loses it at the join): slot-ternary-address-join.md.
3. The frontend gives one form (`i + a` and `*(i + a)` come out as 'a[i]', out/t01.c, t04.c); no line tests src2 (12547 reads src1 only).
4. 12499-12509 (first element with idx 0 and equal base, off, esize); `a[i].x` and `.y` classes: out/v02.c clean.
5. 12579 and 12641 (`ix_written` from the address's instruction); "too far apart counts as written" (2056).
6. NOTHING for the cap (12610 and 12663 drop touches past SC_MAX_TOUCH 8192): slot-touch-cap-wrong-loop-summary.md. Below the cap 12300-12303 uses the list.
7. 12252-12253, 12263 (SC_MAX_CAND), 12281-12283 (one back edge), 12286-12299 (i written once, scope end), 12364-12377 (left only by the test), 12380-12392 (constant start).
8. 12487 (capacity); `sc_make_vitem` refuses past SC_MAX_VIT (12430); 12239 stops at SC_MAX_PAIR; ranges at most one per pair (12771-12794); out/r11.c (20 index arrays) is said, no crash.
9. 12743-12750 (first frame object that holds `base`; `end = o[3] >> 4`, one number per item).
10. 12113 (fall off only) and sc_block 12185-12190 (return/end of function: `sc_sel` selects only items without an inner scope end): NOTHING for return, break or goto out of an inner block: slot-return-in-block-leak-missed.md.
11. NOTHING for return, `*r = b`, `g(b)` (a copy into a local is a move, out/p04.c): slot-struct-move-out-leak.md.
12. 12822-12843 (`changed`, `reached`), 12844-12852 (reporting over reached blocks only).
13. 12815-12817, 12799-12808 (sized from c.ni), 12853-12877 (frees); `maxs` from num_succs.
14. 12527 (`say`) only for a non-variable index; NOTHING for a whole local's address copied to a variable or stored: slot-address-to-variable-unfollowed.md.

**Tried.**  (The NOTHING lines are covered by the five reports above; these are the other probes that did not break it.)
- 3: out/t01.c (`i[a] = ...`) and out/t04.c (`*(i + a)`) give 'a[i]' like `a[i]`; the address is never in src2.
- Loops over a[i] with wrong bounds: out/r01.c (5 elements, 4 freed), r02.c (counting down, `i > 0`), r03.c (start 1), r08.c (`<=`), r09.c (while loop): each says the missed element or "may leak"; out/r06.c (second free loop) says freed twice.
- Loop with `continue` (out/r04.c): 'a[0]' may leak, right. Loop with `break` before the free (out/r10.c): nothing said; the docs give it as design (a loop that breaks joins vaguely, only definite states are said): not claimed.
- Struct arrays with two owned members, nested struct, 2-D array (out/v02.c, v03.c, p08.c): right answers, no crash.
- 20 index arrays (out/r11.c): first 16 followed, rest said as not followed.
- Inlined methods at -O1+ (out/y01.c): `h.clear(); h.clear();` freed twice at every level.
- A local struct copied into another local (out/p04.c): moved, double free reported.
- -O0, -O1, -O2, -Os on every program: no difference in any diagnostic.
- Plausibly by design, not claimed: `g = &b;` stored in a global is silent (same family as slot-address-to-variable-unfollowed.md).

**Open.**  About 75 programs were written; 39 are kept in out/ (the limit is 40). Not reviewed: the callee sc_block (11885-12195) beyond the lines named above, and sc_move, sc_handed, sc_self_arg, sc_loop_edge, sc_flush, sc_refresh, sc_fold_ranges; the inlined-self branch (12646-12653) ran only through out/y01.c; `sc_find_guards` (two index variables) and the variable-bound exact loops (12333-12404) got no test of their own; whether two overlapping frame objects make the scope end depend on scan order (12743-12750) is not settled; whether the address-to-variable report is a bug or the design is the owner's call (the todo list names "address goes to a pointer that may write" as closed only for `view`).

## `ve_block`

- hash: 1383527cf2
- status: draft
- report: owned-local-returned-with-freed-member.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: reports

**Says.**  Transfer function of one basic block for the borrows(member) / dead-source-member flow: it updates per-block state (dead, sure, lost, detached members, pending drop calls, temp address facts) and reports uses of dead borrower members, dead members leaving with an owned object, and view/owned arguments that are returned or stored.

**Needs.**
1. A borrows(member) member read after its source was freed or overwritten is reported (lines 10092-10113).
2. A source freed by a drop argument is dead only once the call has happened (pk_* delayed kill, 10161-10182).
3. A store into a source member kills what borrows from it; a store into the member itself revives it (10134-10159).
4. A call that gets (or may reach) an object with a dead borrower member is reported (10034-10063).
5. An owned object returned or stored with a dead member is reported (10074-10089).
6. A view parameter returned, stored in a global or through a parameter is reported unless allowed (10216-10277).
7. Per-temp address/index facts are recorded for every defined vreg and a changed base or index variable invalidates dead items (10279-10414).

**Checked by.**
1. 10099-10112
2. 10162-10181 (kill at call 10064-10069)
3. 10135, 10142-10159
4. 10051-10062
5. 10075-10088 (only for borrows(member) items; plain owned members of the returned object: NOTHING)
6. 10216-10276
7. 10286-10294, 10390-10414

**Tried.**  Free-then-use, free twice, conditional free, loop, goto, array param with const/variable index (b1-b6), local owner with freed member then use (c2), return/store of foreign member (c5): all reported at -O0 and -O2 identically. Item 5 as plain owned members: not reported (report owned-local-returned-with-freed-member.md, e1-e2, d1-d3).

**Open.**  Lines 10415-end of function not reviewed in depth; a pointer-to-pointer path `(*pp)->buf` after free is silent (c1.c; likely a documented non-followed shape, near yasc-owned-target-of-parameter-not-followed.md); borrows(member) shapes themselves (checks 1-4) only reached by reading, no program written; array param `*b[2]` (a9) silent.

## `lt_addr_base`

- hash: 8dddb7d321
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the state index (variable or path) whose pointer value `op` is, plus *off; -1 otherwise.

**Needs.**  1. op is a vreg value, not `&local`.
2. a temp's recorded alias/base/offset belongs to this block (or joined global).
3. off stays 0 for non-temps.

**Checked by.**  1. line 2733 (is_vreg_value, lt_is_addr).
2. line 2738 lt_temp_valid -> lt_tpos_valid (alias_gen == gen or loaded global).
3. line 2732 *off = 0.

**Tried.**  Nothing breaks it by reading; p1/p2 (out/) go through lt_store_hits_path/lt_arg_target and behave.

**Open.**  Whether a temp alias outlives a reassigned base is lt_instr's job, not looked at.

## `lt_temp_path`

- hash: 2be49100cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Path a temp's value is the address of, or -1.

**Needs.**  1. temp record valid in this block.

**Checked by.**  1. line 2750 lt_temp_valid.

**Tried.**  NOTHING to try beyond p2 (`&x->m` passed to a call): forgotten correctly.

**Open.**  nothing

## `lt_deref_path`

- hash: 3edb466bb4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Path read/written in place by `*T` (T a temp holding a path address) or by a named member of a local/global struct.

**Needs.**  1. op is an lvalue.
2. temp path valid.
3. direct base found only when paths exist (pcap).
4. global member offset matches a recorded member (else a record-less path).

**Checked by.**  1. line 2759.
2. lt_temp_path -> lt_temp_valid.
3. line 2764.
4. lines 2767-2768, falling to lt_path(..., tok 0) at 2774 which only finds existing paths.

**Tried.**  p1: clear(x) then x->m read: member reset, reported.

**Open.**  Array-element global members (idx) not exercised.

## `lt_store_hits_path`

- hash: e7580d83ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Path (base, offset) overwritten by a store through a pointer vreg, found without creating it, else -1.

**Needs.**  1. dest is an lvalue vreg and paths exist.
2. the pointer is a known base+off.

**Checked by.**  1. line 2782.
2. lt_addr_base returns -1 otherwise (2786).

**Tried.**  p1/p2 show forget after a write through a call; direct store-through-pointer not run.

**Open.**  Stores through a pointer with unknown base are not followed (by design).

## `lt_arg_target`

- hash: c4b83925e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  State index whose paths a call forgets for an argument that may be written through, and whether the index itself goes (*self), else -1.

**Needs.**  1. paths exist.
2. `q->next` passed: the member's path.
3. `&q->next` (temp path): the path itself is forgotten.
4. `&s`/`&g`/pointer into them: the whole object.
5. a pointer value from other memory is not followed.

**Checked by.**  1. line 2798.
2. 2801.
3. 2805-2808.
4. 2811-2818.
5. line 2803 returns -1 (documented as unfollowed).

**Tried.**  p1 (clear(x)) and p2 (clear(&x->m)) at -O0: both forgot the tested fact and reported the store.

**Open.**  line 2803 case is a deliberate non-follow. (Verification: p1/p2 are `o0` only because of a correct `no previous prototype for 'f'` warning on line 5, a mismatch in diag mode; q1/q2 = p1/p2 with a prototype are `same` at every level.)

## `lt_tagged_tok`

- hash: a051814c8d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when tok names a member of any tagged union, else 0.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  out/q4.c (verification): tagged `union(k)` with an owned variant member written over (line 15, reported by the tag check), freed then variant switched, and handed to a call: `same`, 4 of 5 lines ran.

**Open.**  nothing

## `lt_members_handed`

- hash: 5a4c67403e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns when an owned member path of T that is moved/may be moved is handed to a call, skipping nulls, silent, tagged and local-frame structs.

**Needs.**  1. t names the right object.
2. array-element paths (pidx>=0) are skipped.
3. a member known null is not reported.

**Checked by.**  1. lt_arg_target (caller).
2. line 2847 pidx test.
3. line 2848.

**Tried.**  q1/q2/q5 (verification) run 7 of 16 lines (no owned member moved, so no warning path): `same`.

**Open.**  Message wording not checked against inline callees.

## `lt_forget_call`

- hash: f485b58240
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forgets paths T's callee may have written; with flags&2 marks T's owned members moved/dropped.

**Needs.**  1. frame-local structs excluded for drop (slot check owns them).
2. only direct members (pidx<0).

**Checked by.**  1. line 2870.
2. line 2875.

**Tried.**  p1/p2 exercised flags&1 only.

**Open.**  flags&2 (drop view param) not run; array-element members (pidx>=0) are left in their state (line 2875).

## `lt_bind_pend`

- hash: 768f024368
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Queues (t, flags, line) for an inlined call's binding.

**Needs.**  1. buffer grown before write.

**Checked by.**  1. lines 2887-2891.

**Tried.**  out/q5.c (verification): `check(e, e->current)` with a static inlined `check(inout Ed *e, Buf *b)`: all 9 lines ran, no false error; `use(e->current)` after the call is reported: `same`.

**Open.**  realloc of 3*cap*4 bytes cannot overflow at realistic sizes.

## `lt_bind_flush`

- hash: 9dea58a9f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies every queued forget and empties the queue.

**Needs.**  1. called when bindings end.

**Checked by.**  trivial: its callers (not read)

**Tried.**  q5 (verification): 5 of 5 lines ran at an inlined call; `same`.

**Open.**  Callers of the flush not read.

## `lt_read_value`

- hash: 410f3825f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  lt_read_var, else the deref path.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `lt_whole`

- hash: 1a188941ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when path v is a global followed whole.

**Needs.**  1. pwhole may be NULL; v is a path index.

**Checked by.**  1. line 2915 checks both.

**Tried.**  none

**Open.**  nothing

## `lt_value_null`

- hash: 4a04cc563a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Null state of op: 0 -> NULL, tracked var/temp/member by its state, anything else SET.

**Needs.**  1. a read of `*p` (lt_read_var also maps memory through p) answering with p's state is only used where p is maybe.
2. a global-whole path is not followed.
3. an unmapped value is taken as set.

**Checked by.**  1. NOTHING in this function (line 2929 takes p's state for `*p`); no false program found: a maybe p dereferenced is reported first.
2. lt_whole 2930/2936.
3. line 2937.

**Tried.**  Reasoned only; `*pp` with maybe pp could not be built without a prior deref report.

**Open.**  Whether an LT_N_NULL temp from a nested load carries over is lt_instr's job.

## `lt_sel_proven`

- hash: 767c68cc8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Proven-not-null test for a '?'-selecting argument: address, nonzero constant, set var, set temp, set member.

**Needs.**  1. an unknown flow is not proven (return 0).
2. `*pp` reads count the inner level, not pp.

**Checked by.**  1. line 2967.
2. test_yasc_result_by_null.py covers maybe_inner_level/nonnull_inner_level.

**Tried.**  out/q3.c (verification): `getcwd(b, 64)` with a `?` parameter is refused (line 9), `getcwd(buf, sizeof buf)` with a local array is clean: `same`, 8 of 18 lines ran.

**Open.**  Line 2954: lt_read_var of `*pp` maps to pp: fine only if pp's fact is the inner one, which the tests claim.

## `lt_null_what`

- hash: d88d426549
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Message text for a null state.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `lt_notmaybe_global`

- hash: 0c8e789374
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when store Q writes a global/static pointer (or element of an array of pointers) whose yasc type is view/owned and not maybe/unchecked.

**Needs.**
1. dest is a symref lval of a named symbol
2. the symbol's type (or array element type) is a single-level pointer
3. yasc qualifier read from that pointer level only

**Checked by.**
1. line 4034-4036 (op, tag, lval, named sym)
2. line 4038-4041
3. line 4042-4043

**Tried.**  Reasoned: 2-D arrays of pointers and structs holding pointers return 0 (a missed warning, safe direction). l1.c (verifier programs, -Wlifetime diag mode): null / maybe-null into `char *g`, into an element of `char *t[2]`, a tested maybe into both, stores into `char *?m`: same, 10 of 11 lines ran.

**Open.**  Not judged: false negatives for `char *t[2][2]`.

## `lt_stores_notmaybe_global`

- hash: 21cff6188c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any STORE of the function satisfies lt_notmaybe_global, so the walk is not skipped.

**Needs.**
1. every STORE is scanned (all next_instruction_index)
2. only an early-out gate: a 0 skips the whole check

**Checked by.**
1. line 4050-4053 loop over all instructions
2. caller lifetime.c 6401 gates it on tcc_state->yasc

**Tried.**  Reasoned; the scan covers every instruction. l1.c: same, 6 of 6 lines ran.

**Open.**  nothing

## `lt_assign_store`

- hash: 9caae8536e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns when a store at instruction I inside a recorded astore range puts a null or maybe-null value into a pointer that is not '?'.

**Needs.**
1. I lies in the range r[0]..r[1) of the record
2. src1 nullness is correct (lt_value_null)
3. only reported once, with the right message for element vs target

**Checked by.**
1. line 4066
2. lt_value_null (helper, not in group)
3. return at 4091; caller 4712 gates on c->report and !cur_inl

**Tried.**  Reasoned: first matching range wins, nested ranges not constructed. l1.c f3/f9/f10 (null into `t[i & 1]`, null through `out char **pp`, a maybe-null merged value into `t[c & 1]`) and tested values (f5, f8): same, 17 of 21 lines ran.

**Open.**  Overlapping astore ranges not tried.

## `lt_sel_forwarded`

- hash: d169d8c1b6
- status: draft
- report: sel-return-forwarded-checks-one-ternary-arm.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if temp ROP at instruction I holds, straight or via ASSIGN copies, the result of a call whose selfwd flag is set.

**Needs.**
1. the def found is the one on the executing path
2. the copy chain ends in FUNCCALLVAL with a valid call id

**Checked by.**
1. NOTHING: lines 4103-4122 scan back by index and stop at the first definition met, not every definition that reaches I (sel-return-forwarded-checks-one-ternary-arm.md)
2. line 4121 id range check

**Tried.**  The scan goes by instruction index across blocks: a temp defined on two ternary arms is judged by the arm emitted last. Confirmed by the verifier: r1.c `return size ? getcwd(buf, size) : malloc(size);` gets no error (o0, missing), r2.c `return size ? nullptr : getcwd(buf, size);` gets a false 'cannot tell' error (o0), at every level: sel-return-forwarded-checks-one-ternary-arm.md. l3.c (plain forward, `getcwd : nullptr`, `malloc : getcwd`): same, 18 of 21 lines ran.

**Open.**  The arm-order fault is reported (sel-return-forwarded-checks-one-ternary-arm.md); `&&`/`||` merges not tried.

## `lt_sel_return`

- hash: 13cdae62c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  At a return in a function whose result a parameter chooses, warns if the returned value is wrong for the parameter's null or not-null state.

**Needs.**
1. record for index i found
2. owned forwarded calls accepted only when selfwd (lt_sel_forwarded)
3. parameter state read right (lt_map, c->cur)

**Checked by.**
1. line 4138
2. line 4141 / lt_sel_forwarded
3. line 4143-4144

**Tried.**  v<0 (unmapped param) gives the 'cannot tell' warning: not shown to be reachable. l3.c (both forms tested, a forward, owned where buf is set, static where buf is null): same, 21 of 21 lines ran. The `?:` false/missing errors (r1.c, r2.c) come from lt_sel_forwarded and the front end's one kind for the whole `?:`.

**Open.**  Unmapped-parameter path untested.

## `lt_entry_state`

- hash: 8b25b573ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills the entry state: members maybe-null/uninit, global temps empty, out-parameter paths fresh, variables by parameter kind.

**Needs.**
1. every slot from nvars up is initialised
2. params get OWN/MAYBE/W_NO by kind
3. non-params start uninit

**Checked by.**
1. lines 5356-5357, 5361-5367, 5368-5369, 5370-5376 cover all slot ranges

**Tried.**  l1.c, l2.c, l3.c: same, 13 of 16 lines ran (5365-5366 out/owned parameter paths and 5369 clink rows not reached).

**Open.**  Slots at or beyond gslot are 0 by line 5357; fine.

## `lt_test_var`

- hash: 74d90cc66e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the variable a CMP/TEST_ZERO tests, or the variable the previous store/assign saved its temp into, and in *also a second variable holding the same value.

**Needs.**
1. the previous instruction is in the same block (t > first)
2. it stores exactly the tested temp (non-lval)
3. destination is a VAR/PARAM that defines its vreg

**Checked by.**
1. line 5390
2. lines 5394-5402

**Tried.**  l1.c (f4, f7 `if ((q = find()) != nullptr)`): same, 7 of 22 lines ran; the store-before-test branch (5393-5410) was not reached.

**Open.**  Interaction with a jump target at t-1 relies on `first`.

## `lt_cond_lt`

- hash: c63893f175
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Normalises a signed compare to `x < K'` and says what the taken jump means; 0 for other conditions.

**Needs.**
1. only signed conditions
2. K+1 does not overflow int32

**Checked by.**
1. TOK_LT/GE/LE/GT only (unsigned tokens differ)
2. line 5422 *k < INT32_MAX

**Tried.**  l2.c (`r < 0`, `r < 1`, `r >= 0` in takes(item, ok: ...) functions): same, 6 of 9 lines ran (the LE/GT branch 5424-5426 not reached).

**Open.**  LE on a 64-bit compared value not considered. Seen by the verifier, not judged: a status test spelled `r <= -1` / `r > -1` is no status predicate (lt_find_preds makes kind 1 only for LT/GE against 0), so `if (r <= -1) return r;` gets the 'cannot tell whether it took' warning that `r < 0` does not: imprecise, not unsound.

## `lt_pred_test`

- hash: fb3a1538c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the predicate the block's last JUMPIF tests (same vreg, constant, kind) and its value on the taken edge, or -1.

**Needs.**
1. flag reader is the JUMPIF right after the CMP/TEST_ZERO
2. vreg, constant and kind match the predicate
3. taken value matches cond

**Checked by.**
1. line 5437-5440
2. line 5449-5458
3. line 5464-5466

**Tried.**  Reasoned: loop-bound (kind 2) uses k+1 on both sides; kinds do not cross-match. l2.c: same, 25 of 31 lines ran.

**Open.**  Whether predicates are killed on reassignment is in other functions.

## `lt_edges`

- hash: a31fa49a94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets what each outgoing edge knows and whether the current context can take it.

**Needs.**
1. taken edge identified by block
2. both edges to one block give no information
3. an already known predicate with the opposite value makes the edge infeasible

**Checked by.**
1. lines 5480-5484
2. lines 5490-5495

**Tried.**  Reasoned: a computed-goto or switch successor is not a JUMPIF so p is -1. l2.c: same, 17 of 19 lines ran.

**Open.**  nothing

## `lt_status_ok`

- hash: 3071710cdf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether status VAL is ok: ==0 for ok:0, >=0 for ok:>=0 (as int32).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  l2.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `lt_status_class`

- hash: 7d9b0d4565
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a `return r` in a takes(p, ok:) function as ok, failure or unknown, and reports the takes call it forwards.

**Needs.**
1. constant maps by mode
2. local's path predicates imply ok or failure
3. kind-1 predicates have K=0 (lt_find_preds enforces kind 1 && k => kind 2)

**Checked by.**
1. line 5524-5525
2. line 5556-5569
3. lifetime.c 6195-6200 in lt_find_preds

**Tried.**  Reasoned: the four inference cases are right for K=0. l2.c (constants, `if (r < 0) return r;`, `r < 1` (error expected and given), `r != 0` with ok: 0, a forwarded q_push status through a local): same, 37 of 41 lines ran.

**Open.**  Redefinition of r between test and return is the predicates' business (other functions).

## `lt_walk_begin`

- hash: a83133df03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the known flags of global temps at the start of a walk.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  l3.c: 4 of 4 lines ran, same.

**Open.**  nothing.

## `lt_sort_events`

- hash: 538f7abaef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stable insertion sort of events by idx.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  l1.c: 7 of 8 lines ran, same.

**Open.**  nothing.

## `lt_setif_test`

- hash: 2928403937
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and fills *x, *pol when instruction i is a SETIF (EQ/NE) fed by the directly preceding CMP x,#0 or TEST_ZERO x on a plain vreg value.

**Needs.**  1. SETIF reads the flags of instruction i-1 (adjacent, nothing between).
2. The compare is against zero, not an lval/symbol immediate.
3. x is a vreg value, not an address.
4. pol matches cond (NE -> 1).

**Checked by.**  1. line 2426 takes t = i-1 only; flags writer is always adjacent by construction (i==0 guarded 2424).
2. line 2433.
3. line 2439.
4. line 2441.

**Tried.**  None needed. c1.c (verifier: `int ok = p != nullptr; if (ok) p->v`, `int z = !p`): same, 13 of 19 lines, clean at every level.

**Open.**  The CMP's width (a 64-bit compare of a pair) is not checked; x is not required to be a pointer, callers (lifetime.c: 5035, 6905) map it to a tracked variable. Not exercised by a program.

## `lt_obj_new`

- hash: 6d7840737e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an object record (growing the arrays up to LT_MAX_OBJ=256) and returns LT_OBJ(j), or -1 when full.

**Needs.**  none beyond the types

**Checked by.**  line 2455 (cap); callers must handle -1: lt_gobj returns it, line 6784 ignores it.

**Tried.**  none c1.c, c2.c, c3.c (verifier): same, 16 of 17 lines (not 2456, the cap).

**Open.**  Frame objects beyond 256 are silently dropped at 6784 (like the cap reports).

## `lt_forget_globals`

- hash: ec6080cfc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets the member paths of every global object (an inlined body starts).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none c3.c (verifier: static inline has_next()/drop_next() on g.next): same, 5 of 5 lines; 'g.next' may be null said after the inlined test at every level, as the design says.

**Open.**  nothing

## `tcc_ir_call_writes_global`

- hash: b853c7636a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether a call of kind gkeep may write global sym: SYS only the libc globals, LEAF only non-static ones, else yes.

**Needs.**  1. gkeep SYS callee writes only globals system headers declare.
2. a LEAF callee cannot reach this unit's statics.

**Checked by.**  1. line 2488 tcc_sys_global.
2. NOTHING when the static's address escaped (stored in a global pointer): line 2490 tests only VT_STATIC.

**Tried.**  2. Compiled a function with `static struct s sg; struct s *gp=&sg;` then `free(sg.p); leaf_fn(); free(sg.p);` directly with armv8m-tcc: 'freed twice' is said although leaf_fn could write gp->p. The judge rejects headers and the global check needs a system-header free, so no judged program exists: not filed. The pack's diag programs show this: a1.c and b2.c (o0) expect 'freed twice' that tcc rightly does not say, as their free is declared in the file and not by a system header, so free itself forgets the globals (design: test_yasc_global_calls.py); a2.c, a3.c (o0) expect nothing but get 'no previous prototype' / 'defined but not used' warnings (program defects); b1.c (o0) includes <stdlib.h>, and the judge's tcc refuses the stale rootfs stdlib.ymi (built for another float ABI), so free is implicit (environment, not a compiler bug); b2.c's `#pragma GCC system_header` is ignored outside an include file; b3.c is rejected (header). None is a compiler bug. c2.c (verifier) runs this function with a leaf call and a user call (6 of 8 lines), same.

**Open.**  Whether a static whose address is taken at file scope should lose the LEAF exemption; GCC's leaf semantics allow it only for non-escaped statics.

## `lt_call_gkeep`

- hash: 6d6dda3fc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the call's gkeep, or 0 when it is unrecorded or galias is set.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none c1.c, c2.c, c3.c (verifier): same, 2 of 2 lines.

**Open.**  nothing

## `lt_arg_galias`

- hash: 85e931a3f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets call->galias when a libc/leaf callee is handed an argument that may point at a global.

**Needs.**  1. A kept/owned argument cannot be written through.
2. A local's address or a constant is safe.
3. A copy/offset chain is followed through the block only.
4. Anything unresolved counts as a global alias.

**Checked by.**  1. line 2508 (k<32; for k>=32 falls to later checks, conservative).
2. line 2513, 2523.
3. lines 2511-2531: depth 6 and ix_def reach IX_REACH; both exits fall through to galias=1 (safe).
4. line 2532.

**Tried.**  none c1-c3 (verifier) ran only the early return (3 of 24 lines): no call there was libc/leaf with a pointer argument.

**Open.**  Conservative design: every loop exit sets galias. The const / no-pointer exemption mentioned in the comment is not in this function (callers filter).

## `lt_forget_globals_call`

- hash: b1e0abfc45
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forgets the paths of the globals the call may write.

**Needs.**  1. Uses the call's gkeep with galias respected.
2. Every global object is visited.

**Checked by.**  1. lt_call_gkeep line 2538.
2. loop 2539.

**Tried.**  none c1.c, c2.c, c3.c (verifier): same, 6 of 6 lines.

**Open.**  Inherits the LEAF static-escape question of tcc_ir_call_writes_global.

## `lt_gobj`

- hash: deb4592917
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds or creates the object for global sym (GPTR per offset); -1 inside an inlined body or without sym.

**Needs.**  1. Same (kind,sym[,off]) gives the same object.
2. Array element size recorded.
3. -1 is handled by callers.

**Checked by.**  1. line 2550.
2. line 2554.
3. callers lt_direct_base/lt_obj_addr return it as 'none'.

**Tried.**  none c3.c (verifier): same, 10 of 10 lines.

**Open.**  Two symbols aliasing one object (alias-symbol class) get two objects; not tried.

## `lt_fobj`

- hash: 407a7dfa2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the local struct object containing frame offset fo, sets *rel.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none c1.c, c2.c (verifier: local struct and array of structs): same, 5 of 6 lines.

**Open.**  nothing

## `lt_whole_global`

- hash: 0f9ec977fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when sym is a global owned pointer followed whole.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none c3.c (verifier: `char *?owned gv; free(gv); gv = malloc(3);`): same, 4 of 5 lines.

**Open.**  nothing

## `lt_direct_base`

- hash: 58e0b20ea4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps an in-place lval operand (local struct slot or global symref) to its object base and offset, -1 none.

**Needs.**  1. Operand is a frame slot with no vreg and not a param/llocal.
2. The global is a struct/array or a whole-owned pointer.

**Checked by.**  1. line 2585.
2. line 2591; the offset is r->addend.

**Tried.**  none c1-c3 (verifier): same, 9 of 12 lines.

**Open.**  Not exercised: global tracking is unreachable in the judge (sys header needed).

## `lt_obj_addr`

- hash: aa0a8b181a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps an address operand (&s, &g, LEA of a local) to its object base and offset, -1 none.

**Needs.**  1. Stack address is a real local, not a param.
2. Global address is not an lval.

**Checked by.**  1. line 2604.
2. line 2606.

**Tried.**  none c1-c3 (verifier): same, up to 6 of 12 lines.

**Open.**  Same as lt_direct_base.

## `lt_member_at`

- hash: e7339379d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether (base b, offset off) is the member rec, setting *idx for array elements.

**Needs.**  1. Offset is the member's own, modulo element size.
2. Negative offsets rejected.
3. Pointer elements need rec->esize>0.

**Checked by.**  1. lines 2631, 2636, 2639-2640.
2. line 2631 (off<0); the pointer branch needs off>foff.
3. line 2639.

**Tried.**  none c2.c (verifier: `a[0].buf`, `a[1].buf` of a local array of struct box): same, 10 of 17 lines.

**Open.**  Nothing found; the judge cannot reach it without a sys header.

## `lt_path`

- hash: 36d7fd9dd1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds or makes the path variable for (b, off), named for diagnostics.

**Needs.**  1. An existing path of the same base/offset (non-indexed) is reused.
2. Capacity checked.
3. Name buffers are large enough.

**Checked by.**  1. line 2653.
2. line 2655.
3. bn is 256 and pstrcpy truncates; pname is sized strlen+3 at 2668 for '->' and NUL; idx suffix is appended by snprintf bounded at 2664.

**Tried.**  none c1-c3 (verifier): same, 28 of 29 lines.

**Open.**  Does not check that pwhole and pidx arrays exist (pidx written unguarded at 2658); lt_vars capacity assumed by pcap.

## `lt_path_ix`

- hash: 7ab96b0a38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds or makes the path for a member in the element at index variable ix.

**Needs.**  1. Same (b,off,ix) reused.
2. Index must be named.
3. Name buffer sizes.

**Checked by.**  1. line 2692.
2. line 2695.
3. pname malloc strlen(bn)+strlen(mn)+1 at 2713; mn at 2706 is advanced past '[]' only when at is set, and get_tok_str(ntok) is assumed equal to mn there (ntok could be 0 when mn was from tok).

**Tried.**  none c1.c (verifier: `a[i].next->v` untested, said 'may be null'): same, 26 of 30 lines.

**Open.**  The mn re-derivation at 2706 uses ntok while `at` came from ntok?ntok:tok; if ntok==0 get_tok_str(0) is wrong. Not reached by any program.

## `lt_src_glob`

- hash: b948ce0b4d
- status: draft
- report: lifetime-global-temp-cap-silent.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the global-temp index a copy/ADD/SUB source reads (src2 only for ADD), or -1.
**Needs.**  1. only copy/ADD/SUB. 2. operand is a plain temp value (not lval). 3. position < nalias and tglob set.
**Checked by.**  1: 3206. 2: 3213. 3: 3214 (the cap that leaves tglob -1 is the open report).
**Tried.**  nothing with NOTHING.
**Open.**  SUB with the global temp in src2 is deliberately not followed (pointer - int only).

## `lt_src_brow`

- hash: 6a3453586e
- status: draft
- report: lifetime-copy-of-ternary-borrow-not-followed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The borrow row a copy/offset source's value borrows from (global-temp row first, else variable row), -1 none.
**Needs.**  1. the variable fallback must find variables whose owners were collected through a global temp. 2. same operand selection as lt_borrow_from.
**Checked by.**  1: NOTHING (lt_src_bvar demands borrow[v]==-2, which is only set after collection). 2: lt_src_bvar mirrors the pointer_var selection.
**Tried.**  out/a1.c, b2.c, b3.c: `p = c ? a : b; q = p;` / `p + 1` / `1 + p`, free(move(a)), use(q): no diagnostic at any level (new bug, see report); out/c1.c (if/else assignments) is fine. out/b1.c (`use(p)`, with `q` left unused) judged o0 only for tcc's extra "unused variable 'q'" warning on line 9 (the program's own unused variable); line 11 is reported.
**Open.**  nothing.

## `lt_use`

- hash: 4d1b43903c
- status: draft
- report: inline-drop-message-differs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  A read of v: reports a use after its owner (or itself) was moved/freed once, then forgets it.
**Needs.**  1. row variables go through lt_brow_use. 2. MOVED state means moved. 3. message wording matches how it went (move_drop).
**Checked by.**  1: 3239. 2: 3244. 3: 3254/3263 (the "freed" vs "moved" difference at -O1 is the open report).
**Tried.**  a2, a3, a4 report as expected.
**Open.**  nothing.

## `lt_owner_gone`

- hash: bf911f5cab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every borrower (single-owner and row members) of o that is still OWN as MOVED.
**Needs.**  1. all borrowers covered: single (borrow[v]==o) and rows. 2. nv covers path vars.
**Checked by.**  1: 3275 and 3279. 2: NOTHING (c->nv not examined).
**Tried.**  a2/a4 and c1 exercise both loops; no failure.
**Open.**  whether nv includes member paths.

## `lt_move`

- hash: b0b4a9b690
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Marks v moved (or freed), warns for a use/double free if it already was, then kills its borrowers.
**Needs.**  1. an already moved v is reported once with right wording. 2. state, line, drop recorded. 3. borrowers invalidated.
**Checked by.**  1: 3291-3299. 2: 3301-3303. 3: 3304.
**Tried.**  c1/a1 free after move paths: fine.
**Open.**  a possibly-moved v is left MOVED (not "may"), so later reads say "is".

## `lt_leak`

- hash: 1929067c5f
- status: draft
- report: owned-local-returned-with-freed-member.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns if owned v (a variable, not a member) still owns memory at a loss point.
**Needs.**  1. only owned variables, 2. not for members, 3. skip silent/no_leak.
**Checked by.**  1-3: 3312.
**Tried.**  nothing beyond the existing paths; owned-member leaks are other reports.
**Open.**  nothing.

## `lt_frame_obj`

- hash: 5f7eb42b0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when base b is a frame struct object.
**Needs.**  none beyond the types (okind index -2-b valid).
**Checked by.**  3322.
**Tried.**  e1.c (verification: `b->p = make();` through an inout parameter) ran both lines, judged same.
**Open.**  nothing.

## `lt_path_root`

- hash: ac966e9624
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows pbase until a variable (or negative object base) is reached.
**Needs.**  none beyond the types; pbase chain is acyclic (built in order).
**Checked by.**  3329 (paths are numbered after their bases, lt_forget comment).
**Tried.**  e1.c (verification) ran all 5 lines, judged same.
**Open.**  nothing.

## `lt_path_overwrite`

- hash: c2ea9f8117
- status: draft
- report: yasc-null-forgotten-by-move-of-member.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns that an owned member path reached through pointer/alias/global leaks when assigned again.
**Needs.**  1. skip silent, inlined, fresh, non-set. 2. skip tagged members, local struct members, read-only param views. 3. unknown state counts as owning.
**Checked by.**  1: 3342. 2: 3344, 3349-3353. 3: 3354-3355.
**Tried.**  e1.c (verification): `b->p = make();` of `inout struct box *b` reports 'b->p' leaks, as expected; 14 of 18 lines, judged same.
**Open.**  a global root (root<0 other than frame object) is skipped as a whole.

## `lt_events_at`

- hash: 5139d28d36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies scope-end events at instruction i: leak check, state reset, forgetting links and paths.
**Needs.**  1. a variable going out of scope is reset to UNINIT. 2. its links/paths forgotten. 3. inlined result set null-maybe.
**Checked by.**  1: 3379. 2: 3380-3385. 3: 3373.
**Tried.**  a1-a4 run the non-result branches.
**Open.**  the LT_EV_RESULT branch was not run.

## `lt_ends_flow`

- hash: 0755f501c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for jump, returns, ijump, switch table, trap and noreturn calls.
**Needs.**  1. every op that has no fall-through is listed. 2. conditional jumps return 0.
**Checked by.**  1: 3393-3400. 2: default via cfg.
**Tried.**  nothing; noreturn path is cfg.c's.
**Open.**  nothing.

## `lt_pres_owner`

- hash: 702696b3a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For an inlined view-result variable, the one owner its parameters were bound to; -1 none/several; -2 not such.
**Needs.**  1. unbound parameters (b<0) ignored. 2. differing owners give -1. 3. r[1]<0 means unknown.
**Checked by.**  1: 3418-3422. 2: 3419-3420. 3: 3424.
**Tried.**  e2.c (verification: `static inline char *view next(inout char *s)`, `v = next(p); free(p); use(v)`) reported at every level; 14 of 15 lines, judged same.
**Open.**  several bound owners (the -1 return), borrows(a, b) results.

## `lt_call_result_owner`

- hash: 1139f25bd0
- status: draft
- report: borrow-chain-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The owner a call result temp borrows from, -1 none.
**Needs.**  1. operand is a temp value. 2. tcall valid and in range.
**Checked by.**  1: 3433-3435. 2: lt_tcall, 3438.
**Tried.**  e3.c (verification: `v = first(first(p)); free(p); use(v)`) reported; 5 of 6 lines, judged same.
**Open.**  nothing.

## `lt_borrow_from`

- hash: 987580205a
- status: draft
- report: borrow-chain-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The owned variable a pointer computed by q points into (copy, offset, borrowing call result, inlined view result), -1 none.
**Needs.**  1. a single owner only; several owners must go to the row path. 2. never self or non-owned.
**Checked by.**  1: 3477-3478 follows borrow[from]; borrow -2 is left to lt_src_bvar (see lt_src_brow). 2: 3479.
**Tried.**  a1-a4 reached 14 of 27 lines; the several-owner copy of a ternary is the new bug via lt_src_bvar.
**Open.**  lines 3453-3473 (calls, inlined results).

## `lt_src_bvar`

- hash: 805270c9a7
- status: draft
- report: lifetime-copy-of-ternary-borrow-not-followed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The variable whose copy/offset is read, when it borrows from several owners; else -1.
**Needs.**  1. v tracked, not owned. 2. borrows from several owners (borrow==-2, count>=1) at the time of the call, also during collection.
**Checked by.**  1: 3494. 2: 3494 only after collection: during collection borrow[v] is not yet -2 when the owners came through a global temp (3041-3048 sets it later).
**Tried.**  out/a1.c, b2.c, b3.c show the missing warning at -O0.
**Open.**  nothing.

## `tcc_ir_lt_inline_sresult`

- hash: dd8a21ee55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records, for an inlined call returning a borrowing struct, a result record (lt_sres) naming the caller variables its borrowed parameters were bound to, and makes the result slot a silent followed struct.

**Needs.**  1. ftype, callee non-null; result struct borrows; callee has a result-bind code.
2. lt_ip_var[k] is valid (-1 or a var) for every k in the code mask (k < 28).
3. size/object cap: at most 32 sobjs, size <= 256, pointer mask non-empty.
4. More than 4 bound parameters is recorded as n = -1 (consumer treats it as unknown).
5. A loc already followed is reused, not duplicated.

**Checked by.**  1. line 406. 2. lt_ip_var is 28 wide (tccir.h:1085), YASC_BORROWS_MAX_PARAMS bounds k; stale entries from an earlier call are the caller's (lifetime.c:314) job. 3. line 415, 418. 4. lines 431-435. 5. lines 409-411.

**Tried.**  Verifier: out/lt1.c (`// diag: -Wlifetime`, yasc; static inline `struct tokenizer borrows(src)` / `borrows(a, b)` results used after `free` of the source, and a clean use in a block): same, the use-after-free reported at -O0 and every level (15 of 28 lines; the new-sobj branch 413-422 and n == 4 not run). Stale lt_ip_var entries from a previous outermost inline were not tested.

**Open.**  Whether lt_ip_var is reset between inlined calls; how the consumer treats n = -1.

## `tcc_ir_lt_scope_end`

- hash: 3c2ce91b2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds a scope-end event for every followed variable among the symbols top..bottom.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `lt_call`

- hash: 5c55aa589c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the zero-initialised call record for CALL_ID, growing the table to call_id+16.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `yf_lookup`

- hash: 7d289bef3a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the yasc-facts record of a call, or NULL if unnoted, out of range, or the function has more than 65536 calls.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_yf_note_call`

- hash: fce7569790
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes from the callee's yasc types the per-call masks of parameters that do not escape (noescape), are read-only, are destroyed (drop), and whether the result is fresh owned memory.

**Needs.**  1. noescape only for a pointer view parameter, not owned/unchecked, and not one the result may borrow from.
2. A borrowing struct result makes every parameter flow through the result (through_result = ~0).
3. readonly only if the pointee is const.
4. drop only for an owned+drop pointer, checked, not taken.
5. fresh only for an owned, checked, not-taken pointer result.
6. Parameters beyond 32 get no facts.

**Checked by.**  1. line 502-505. 2. line 494-495. 3. line 506. 4. lines 499-501. 5. lines 520-521. 6. loop bound i < 32 and the masks default to 0.
That a view parameter really is not stored elsewhere (through another parameter or a global) is the yasc checker's guarantee, outside this function.

**Tried.**  Verifier: out/lt3.c (diag, yasc: view/inout/restrict/owned/drop parameters, calls `peek(&x)`, `malloc`, `free`, a block with an owned local): same, 28 of 31 lines (borrowing results 491-495 in lt1.c). The facts are only noted without -ccompat (strict lifetimes), so only the diag mode reaches them; the runtime judge builds with -ccompat.

**Open.**  A view parameter stored into an inout struct member: whether the checker rejects it for every form was not tested.

## `tcc_ir_yf_param`

- hash: 0fe73ba55c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the readonly bit if parameter PIDX of the call does not escape.

**Needs.**  1. IR parameter index corrected by one when the call has a struct-return buffer.
2. Unnoted call gives 0.

**Checked by.**  1. lines 531-532 (sret_calls). 2. yf_lookup.

**Tried.**  out/lt3.c (verifier): same, 9 of 11 lines (no sret call). The safe answer is 0.

**Open.**  Whether sret_calls is set before the FUNCPARAMVAL of the call is consumed.

## `tcc_ir_yf_param_drop`

- hash: 61be1e0359
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if parameter PIDX of the call destroys its owned argument.

**Needs.**  Same sret adjustment and unnoted call as yf_param.

**Checked by.**  lines 545-546, yf_lookup.

**Tried.**  out/lt1.c, out/lt3.c (verifier): same, 5 of 7 lines (544-546 not run).

**Open.**  As yf_param.

## `tcc_ir_yf_result_fresh`

- hash: f2f1ed1474
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether the call's result is fresh owned memory.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `yfa_idx`

- hash: bc583ef34f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a vreg to its index in the alias matrices, or -1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `yfa_derives`

- hash: 04d3058fbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the ops through which a pointer value derives another (assign, lea, add, sub).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `yfa_val`

- hash: b04cc5a0e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the vreg an operand reads as a value, or -1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `yfa_free`

- hash: 93fd70af92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the matrices of an alias set.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_yf_alias_apart`

- hash: 4108d48b36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if some exclusive root derives X but not Y or Y but not X, so memory through X and Y cannot overlap.

**Needs.**  1. a non-NULL.
2. d[k] (every def derives from the root) and m[k] (closure) are right, from yfa_build.
3. X and Y index valid vregs.

**Checked by.**  1. line 789 tests !a only AFTER yfa_idx(a, ...) dereferences it (line 788); the callers guard it: load_cse.c:937 (dc->yf), 1764 and 2051 before iload_keep_apart. 2. yfa_build. 3. yfa_idx.

**Tried.**  Read the three callers: all guard a, so the late test is not reachable. out/lt3.c (verifier: `join(inout int *restrict p, inout int *o, int c)`): same, 6 of 8 lines.

**Open.**  Correctness of yfa_build's m/d closure (code covers phis and mac operands; not attacked here).

## `tcc_ir_yf_alias_new`

- hash: 3b60e6a522
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the alias facts, or NULL if there are no roots.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_yf_alias_delete`

- hash: bd310ea02c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees an alias set; NULL ok.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ix_name`

- hash: 176b907af8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The name token of index variable v from the lt_inames table, 0 if absent.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a4.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_read_var`

- hash: 29a9b7e959
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The tracked variable an operand's value or `*p` reads, -1 for none, address-of, or a temp not read as value.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_temp_valid`

- hash: bca2ceda47
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vreg is a temp whose recorded facts are valid in this block (loads global-temp facts on demand).

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_pointer_var`

- hash: 0ce75c2395
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a temp, its palias if valid, -1 if stale; for a var/param, its mapped variable.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_deref_var`

- hash: 9434140787
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The variable pointed into by the pointer in a lvalue VREG operand, else -1 (a predicate whose 'no' only drops a diagnostic).

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_deep_ptr`

- hash: 2074bf035a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The inout parameter whose deeper level a vreg's pointer points into (tdeep/vdeep), -1 otherwise; only gates -Wparam-access warnings.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_ro_var`

- hash: 430d992e83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain local VAR (not inout, outarg, or out) whose read-only fact can be tracked.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_ro_ptr`

- hash: 9b14a3a75c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The local whose read-only value a vreg holds (tro for temps, LT_RO state for vars), -1 otherwise; only gates a warning.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_ro_value`

- hash: 6097987774
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Alias of lt_ro_ptr.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_ro_name`

- hash: bdf7ac65ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name for a read-only report: the variable's name, or a generic phrase when r is not a variable.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a5.c (the read-only write error) (opus verification), judge `same`.

**Open.**  nothing.

## `lt_deep_value`

- hash: a2abaaba96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The inout parameter whose deeper pointer the operand's value points into, via `*pp` of a non-struct inout param or lt_deep_ptr; only gates a warning.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c, out/a5.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_unlink`

- hash: 51d95b2281
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every variable linked to path k as possibly null (LT_N_NULL) because the path's value changed; a no-op without links.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c (lines 2355-2357 not reached) (opus verification), judge `same`.

**Open.**  nothing.

## `lt_path_reset`

- hash: f449f8a7a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unlinks path k and sets its state to unknown, not owning, may-be-null.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  ran under out/a3.c, out/a4.c (opus verification), judge `same`.

**Open.**  nothing.

## `lt_forget`

- hash: 4c0a5099af
- status: draft
- report: lifetime-forget-aliases-ignores-index-paths.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets (lt_path_reset) every path whose base is b, transitively, plus b itself when self and b is a path.

**Needs.**
1. a path's base has a smaller index than the path (one ordered pass finds all descendants).
2. every path that may denote memory changed by the write is reachable through pbase from b.

**Checked by.**
1. lt_path / lt_path_ix append paths after creating their base (base is found first): lifetime.c: lt_path.
2. NOTHING in this function: same-offset paths of other bases are left to lt_forget_aliases, which has a gap (below).

**Tried.**  Condition 2 for different-index paths of the same base: out/a1.c, out/a2.c ("o0": the error is missing).

**Open.**  lt_forget's own loop is correct for its contract; the missing alias is in lt_forget_aliases. Report: lifetime-forget-aliases-ignores-index-paths.md.

## `lt_forget_aliases`

- hash: f1aceef7a6
- status: draft
- report: lifetime-forget-aliases-ignores-index-paths.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  After a write to path k, forgets (lt_forget self) every path with the same member offset and name through another base, unless it is a parameter/global path of a frame struct.

**Needs.**
1. any path that may be the same memory as k is forgotten.
2. paths of the same base are the same memory only when they are the identical path (same index).
3. a frame struct's path cannot alias a parameter's or global's path.

**Checked by.**
1. NOTHING for the same base with another index variable (`pbase[p] != b` skips it), nor constant vs variable index (poff differs).
2. NOTHING: pidx is never compared.
3. lt_frame_obj and lt_path_root TYPE_PARAM test (lines 2400-2406).

**Tried.**  `if (e->arr[i].b==nullptr) return; e->arr[j].b=nullptr; e->arr[i].b[0]=0;` -> no error (out/a1.c, "o0"); constant `arr[1]` checked then `arr[i]` stored (out/a2.c, "o0"); different base `g->arr[1]` (out/a3.c, rewritten by the verifier with a prototype and `e` not inout, since the first version drew two true extra warnings): reported correctly, `same`.

**Open.**  Aliasing through a pointer to the element itself (`Cmd *c = &e->arr[1]; c->b = nullptr`) not tried. Frame-object exemption (3) not attacked.

## `un_free_records`

- hash: 39c89780f0
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It frees and NULLs every untracked-pointer bookkeeping array in the IR state (dp_names, dp_fnames, dp_alloca_slots, un_vars, un_events, un_outparam, un_aggs) and zeroes their counts.

**Needs.** 1. `ir` is a valid `TCCIRState` whose fields match the layout this function expects.

**Checked by.** 1. caller `source/ir/lifetime.c: tcc_ir_lt_free` and the cleanup at `source/ir/lifetime.c:7971` guarantee `ir` is a live IR state.

**Tried.** 22 of 22 lines ran in every "same" verdict (r1_2 through r4_6); no program broke it.

**Open.** Nothing.

## `tcc_ir_lt_free`

- hash: e951da4c5b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It releases all lifetime-analysis state from the IR by calling `lt_free_records`, `un_free_records`, `tcc_ir_ab_free`, freeing `tag_notes`, and calling `tcc_ir_w1c_free`.

**Needs.** 1. `ir` is a valid `TCCIRState`.

**Checked by.** 1. caller `source/ir/gen/state.c: tcc_ir_free` guarantees `ir` is valid.

**Tried.** 7 of 7 lines ran in every "same" verdict; no program broke it.

**Open.** Nothing.

## `lt_bset_add`

- hash: 7761f10d3f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It adds owner `o` to a borrower's owner set (`set`/`*cnt`), setting the via flag when `via` is nonzero, and silently drops the owner when the set is already at capacity.

**Needs.** 1. `set` points to a buffer of at least `LT_MAX_BOWN` `int32_t` entries. 2. `cnt` points to a valid `uint8_t`. 3. `o` is a non-negative owner index.

**Checked by.** 1. caller `source/ir/lifetime.c:3512` and `source/ir/lifetime.c:3599` pass `c->vbset + v * LT_MAX_BOWN` / `c->sbset + k * LT_MAX_BOWN`, which are allocated at that stride. 2. same callers pass `&c->vbcnt[v]` / `&c->sbcnt[k]`. 3. NOTHING.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** No yasc-shaped program was produced that would activate the lifetime flow and call this function; the `via`-before-capacity ordering flagged in the reviewer's analysis was not exercised.

## `lt_freed`

- hash: a3a47c3ef3
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the string "released" when `v` is an in-range handle-kind variable or member path, and "freed" otherwise.

**Needs.** 1. `v` is a valid index into `c->ir->lt_vars` (i.e. `v < c->nvars + c->npaths`).

**Checked by.** 1. The function checks bounds itself at L1820 (`v < c->nvars + c->npaths`); callers at L2855 and L2859 pass `v` derived from iteration over the valid range.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** No program exercised the distinction between "released" and "freed" wording.

## `lt_name`

- hash: 509078298d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the display name of variable `v`: a member-path name from `c->pname` when `v >= c->nvars`, otherwise the token string from `c->ir->lt_vars[v].tok`.

**Needs.** 1. `v` is in `[0, c->nvars + c->npaths)` so the array access is in bounds.

**Checked by.** 1. callers iterate `k` over `[0, c->npaths)` and compute `v = c->nvars + k`, or pass `v` from `c->nvars`-bounded loops.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** No program exercised the member-path name branch (`v >= c->nvars`).

## `lt_maybe_fixit`

- hash: 720a903be0
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It emits a fix-it suggestion (`*?name`) at the declaration line of a plain local `v` that is given null, using static buffers for the note text.

**Needs.** 1. `v` is a valid variable index with a non-zero `.line`. 2. `warn_lifetime` is enabled (checked internally at L1837).

**Checked by.** 1. caller `source/ir/lifetime.c:5188` guards on `ir->lt_vars[v].implicit_view` before calling. 2. L1837 checks `!line || !tcc_warn_wanted(warn_lifetime)` and returns early.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The static-buffer reuse (160/72/80 bytes) was not exercised; concurrent or reentrant calls could overwrite each other but no program tested this.

## `lt_silent`

- hash: 885ba053b3
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true when reporting is suppressed for variable `v` (either globally via `!c->report` or per-variable via `c->ir->lt_vars[v].silent`).

**Needs.** 1. `v` is a valid index into `c->ir->lt_vars`.

**Checked by.** 1. callers at L2847 and L3030 pass `v = c->nvars + k` from bounded loops.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_owned`

- hash: b897b6656c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns whether variable `v` has the `LTV_OWNED` kind bit set.

**Needs.** 1. `v` is a valid index into `c->ir->lt_vars`.

**Checked by.** 1. callers at L2847 and L2875 pass `v = c->nvars + k` from bounded loops.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_maybe`

- hash: 6abc8abe2e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns whether variable `v` has the `LTV_MAYBE` kind bit set.

**Needs.** 1. `v` is a valid index into `c->ir->lt_vars`.

**Checked by.** 1. caller at L2848 passes `v = c->nvars + k` from a bounded loop.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_out`

- hash: 3c6b22266f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns whether variable `v` has the `LTV_OUT` kind bit set.

**Needs.** 1. `v` is a valid index into `c->ir->lt_vars`.

**Checked by.** 1. callers at L3079 and L3098 pass `v` from the flow's variable tracking.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_inout`

- hash: eea11dbf26
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns whether `v` is a valid in-range index and its `.inout` field is nonzero.

**Needs.** (none — the function bounds-checks itself at L1873)

**Checked by.** —

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_tpos_valid`

- hash: ec59e126b5
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns whether the per-temp facts recorded for position `pos` are valid in the current block; for a global temp it loads the joined facts from `g_*` tables into the local arrays and returns 1.

**Needs.** 1. `c->nalias` is the correct upper bound for `pos`. 2. `c->tglob`, `c->g_alias`, `c->g_palias`, `c->g_tbase`, `c->g_toff`, `c->g_taddr`, `c->g_tcall`, `c->g_line` are valid arrays indexed by `g`. 3. `c->gen` is the current generation counter.

**Checked by.** 1. L1881 bounds-checks `pos` itself. 2. NOTHING. 3. NOTHING.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer identified that `lt_tpos_valid` does not carry `terr`, `tdeep`, `tderiv`, or `xidx` for global temps (paths 1, 3, 5 of the analysis); no program exercised a cross-block global temp to confirm or refute the omission.

## `lt_deref_line`

- hash: 92d2efad43
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the source line where a dereference of `op` should be reported: the temp's recorded definition line when `op` is a valid global temp, otherwise the caller-supplied `line`.

**Needs.** 1. `op` is a valid `IROperand`. 2. `c->tglob` and the alias arrays are set up for the current function.

**Checked by.** 1. L1909 validates `vreg`, type, and bounds before proceeding. 2. NOTHING.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted that `c->tline[pos]` could be zero for synthetic temps (path 9); no program produced a global temp with a zero recorded line to confirm or refute this.

## `lt_tcall`

- hash: aa5c957a49
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the call id whose result temp `pos` holds (through copies), or -1 if the fact is not valid in the current generation.

**Needs.** 1. `pos` is a valid alias-array index. 2. `c->gen` matches the generation recorded in `c->tcall_gen[pos]`.

**Checked by.** 1. `lt_tpos_valid` is called first (L1918) and bounds-checks `pos`. 2. L1918 checks `c->tcall_gen[pos] != c->gen`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_terr`

- hash: cc1ca86be9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the call id whose error word (`r >> 32`) temp `pos` holds, or -1 if the fact is not valid in the current generation.

**Needs.** 1. `pos` is a valid alias-array index. 2. `c->terr_gen[pos]` matches `c->gen`.

**Checked by.** 1. `lt_tpos_valid` bounds-checks `pos` (L1926). 2. L1926 checks `c->terr_gen[pos] != c->gen`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer identified that `lt_tpos_valid` never loads `terr`/`terr_gen` from the global-temp table (path 1); no program produced a cross-block error-word temp to confirm or refute this.

## `lt_tnull`

- hash: 9e22315b6c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the null-state of temp `pos`: the joined path state from `c->cur[c->gslot + g]` when `pos` maps to a global temp, otherwise the local `c->tnull[pos]`.

**Needs.** 1. `pos` is a valid index into `c->tnull` and `c->tglob`. 2. `c->gslot + g` is a valid index into `c->cur`.

**Checked by.** 1. NOTHING. 2. NOTHING.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Callers at L2933 and L2961 guard with `lt_temp_valid` before calling, which indirectly bounds-checks `pos`; the direct guarantee is not a single line.

## `lt_map`

- hash: f32fc7f94f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It maps an encoded `vreg` to its internal variable index: through `map_var` for VAR vregs, `map_param` for PARAM vregs, `alias` for TEMP vregs, or -1 if out of range or unknown type.

**Needs.** 1. `vreg` is a valid encoded vreg (decodes to a known type). 2. `c->nmap_var`, `c->nmap_param`, `c->nalias` are the correct array sizes.

**Checked by.** 1. L1941 dispatches on the decoded type; unknown types fall through to -1. 2. L1944 and L1946 bounds-check against `nmap_var`/`nmap_param`; the TEMP case delegates to `lt_tpos_valid` which bounds-checks `pos`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_is_addr`

- hash: 93d899d184
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true when the operand is a local variable's address (a `STACKOFF` tag with `is_local` true, `is_lval` false, and not a local-local).

**Needs.** (none — pure predicate on `IROperand` fields)

**Checked by.** —

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_lea_of_local`

- hash: f795dc824e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true when instruction `q` is a `LEA` whose source is a local variable's stack offset (not a local-local).

**Needs.** (none — pure predicate on instruction and operand fields)

**Checked by.** —

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_frame_mem`

- hash: 19e47eafa1
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true when the operand is a `STACKOFF` lvalue with no vreg, indicating a frame slot read or written in place.

**Needs.** (none — pure predicate on `IROperand` fields)

**Checked by.** —

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted (path 7) that a register-local or parameter lvalue with no independent frame slot has the same shape; no program produced such an operand to confirm or refute the misclassification.

## `lt_alloca_load`

- hash: e41b3344c2
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true when the operand is a frame-slot load whose stack offset matches one of the recorded alloca slots in `ir->dp_alloca_slots`.

**Needs.** 1. `ir->dp_alloca_slots` is a valid array of `ir->dp_nb_alloca_slots` entries. 2. `op` is a valid `IROperand`.

**Checked by.** 1. NOTHING. 2. `lt_frame_mem` (called at L1980) validates the operand shape.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted (path 8) that alloca-result pointers held in temps or locals are not recognized; no program produced such a pattern.

## `lt_call_id`

- hash: fe20fb5e02
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It decodes a call id from the immediate in `enc_op` and returns it if it is in range and noted, or -1.

**Needs.** 1. `ir` and `calls` are valid. 2. `calls->v` has at least `calls->n` entries.

**Checked by.** 1. NOTHING. 2. L2002 checks `id >= 0 && id < calls->n`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `lt_borrowed_arg`

- hash: 993ea6d7c0
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the call id when the call's `borrows` bitmask indicates the result borrows from argument index `k` (after subtracting implicit parameters), or -1.

**Needs.** 1. `ir` and `calls` are valid. 2. `call->borrows` is a valid bitmask.

**Checked by.** 1. `lt_call_id` validates `ir`/`calls` indirectly. 2. L2011 checks `!call || !call->borrows` before reading.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted (path 11) that hidden sret-buffer parameters may shift the index; no program produced a borrowing struct-return call to test this.

## `lt_borrowed_deref`

- hash: a21921d5c1
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true when the call's `bderef` bitmask indicates the result borrows through a dereferenced argument at index `k`.

**Needs.** 1. `ir` and `calls` are valid. 2. `call->bderef` is a valid bitmask.

**Checked by.** 1. `lt_call_id` validates indirectly. 2. L2022 checks `call` is non-null before reading `bderef`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `ix_def`

- hash: b33097dbd0
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It scans instructions backward from `at` to `from` (up to `IX_REACH` steps) and returns the index of the last instruction that defines vreg `v`, or -1.

**Needs.** 1. `ir->compact_instructions` is a valid array covering `[from, at)`. 2. `from <= at`.

**Checked by.** 1. NOTHING. 2. L2040 loop condition `j >= from` prevents underflow; callers pass `from` as a block start.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `ix_written`

- hash: f4e95bc702
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns true if vreg `v` is written in `[from, at)`, or conservatively true if the interval exceeds `4 * IX_REACH` instructions.

**Needs.** 1. `ir->compact_instructions` is valid for `[from, at)`. 2. `from <= at`.

**Checked by.** 1. NOTHING. 2. L2056 handles the large-interval case before the loop; the loop itself is bounded by `at`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted (path 6) that the distance-based conservative rule can disable valid index tracking in long straight-line code; no program produced such a pattern.

## `ix_var`

- hash: 660e39e86d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It traces a value operand through up to 6 hops of ASSIGN/LOAD/ZEXT/SAR-through-SHL definitions to find the underlying int local or parameter vreg, returning -1 if the chain is invalid, the address is taken, or the variable was written since.

**Needs.** 1. `ir->compact_instructions` is valid for `[from, at)`. 2. `from <= at`. 3. `op` is a valid `IROperand`.

**Checked by.** 1. NOTHING. 2. `ix_def` bounds the backward scan. 3. L2078 validates `op` before proceeding.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `ix_var_delta`

- hash: 44cb9effef
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the int local/parameter `v` such that `op`'s value equals `v + *delta`, recognizing `v+c`, `v-c`, `c+v` patterns with immediate constants, or delegating to `ix_var` for plain copies.

**Needs.** 1. `ir->compact_instructions` is valid for `[from, at)`. 2. `from <= at`. 3. `op` is a valid `IROperand`.

**Checked by.** 1. NOTHING. 2. `ix_def` bounds the scan. 3. L2125 validates `op` fields before proceeding.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted (path 2) that a variable offset (`i + k` where `k` is not immediate) is rejected; no program produced such a pattern.

## `ix_scaled_d`

- hash: 45490468b6
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It returns the int local/parameter `v` such that `op` holds `(v + *delta) * scale`, recognizing SHL or MUL with an immediate scale factor.

**Needs.** 1. `ir->compact_instructions` is valid for `[from, at)`. 2. `from <= at`. 3. `op` is a valid `IROperand`.

**Checked by.** 1. NOTHING. 2. `ix_def` bounds the scan. 3. L2162 validates `op` fields before proceeding.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** Nothing.

## `ix_scaled`

- hash: be07dd531c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** It calls `ix_scaled_d` and returns the variable index only when `delta` is zero (pure `v * scale`), rejecting any offset.

**Needs.** 1. Same as `ix_scaled_d`.

**Checked by.** 1. Same as `ix_scaled_d`.

**Tried.** No program reached this function; every "same" verdict lists it under "did not run".

**Open.** The reviewer noted (path 4) that rejecting all nonzero deltas loses valid `(i+1)*scale` array-member paths; no program produced such a pattern.

## `lt_ctx_merge`

- hash: b9f47c2178
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges a context (known k, values v, state st) into a block's context list: same-knowledge context, new one, or the best-overlapping one with known bits intersected; returns 1 if anything changed.

**Needs.**
1. v is masked by k (so equal-known contexts compare equal).
2. When merged into `best`, the kept known set is only bits both know with equal values, and bv is masked to it.
3. States of the merged contexts are OR-ed (may-bits only grow).
4. After a known set shrinks, contexts that became equal are fused and the list stays compact (swap-with-last, m follows).
5. max >= 1 so best is a valid index.

**Checked by.**
1. line 6095.
2. lines 6110, 6115-6117.
3. lines 6101, 6121-6122, 6127-6128.
4. lines 6124-6138 (restart j=-1; m re-pointed 6134-6135).
5. lifetime.c: tcc_ir_lifetime_check (nctx>=1: ctxmax>=1 at ~7120-7135).

**Tried.**  No NOTHING. Ran m1.c (5 flags tested twice around an `if (c)` free, 8-context cap) at -O0..: no false report. Not shown to reach the merge-at-max lines (6108-6117); the judge printed no line counts for it. Verifier (claude-opus-5-5): m1.c judged o0 only for its own missing prototype (-Wmissing-prototypes is on in the safe default, decl.c:1826; no lifetime diagnostic); out/m1b.c (m1.c plus a prototype) ran 26 of 37 lines including the merge-at-max lines 6108-6117: no false report. out/c1.c ran 35 of 37: same.

**Open.**  Merge-at-max precision loss is the design of open report lifetime-context-budget-false-positive; no false report reached here.

## `lt_ctx_collapse`

- hash: 87ae78cfb9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Joins all of a block's contexts into context 0: OR of states, known set = bits all agree on.

**Needs.**
1. Known bits kept only where all contexts know and agree.
2. bv[0] masked to the new bk[0].
3. States OR-ed.

**Checked by.**
1. line 6152 (bv[0] already masked, so xor only differs on shared-known bits).
2. line 6153.
3. lines 6150-6151.

**Tried.**  Not exercised (needs 24 iterations of a loop with predicates). Verifier (claude-opus-5-5): out/c2.c (a loop of 25 chained `if (fN+1) fN = 1` around an owned pointer) runs past LT_CTX_ITERS: all 10 lines ran, no false report.

**Open.**  nothing

## `lt_leaves_past_end`

- hash: 728f6aff05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the extra edge out[num_succs] leaves the function: a JUMPIF to a target >= n, or falling off the end without a flow-ending last instruction.

**Needs.**
1. Every way past the end is detected, including an unconditional JUMP to n.
2. last instruction of the block is valid (end_idx >= 1).

**Checked by.**
1. JUMPIF at 6164, fall-off at 6166; an unconditional JUMP with target >= n is NOT detected (lt_ends_flow(JUMP)=1 -> 0).
2. blocks are non-empty by construction (cfg).

**Tried.**  a3.c ran it (lines 6163,6164,6166, not 6165): no difference. A JUMP to n was not constructed: the frontend always emits a return at the end.

**Open.**  Whether any pass leaves a JUMP past the last instruction without a return.

## `lt_result_writes_through`

- hash: 8aa7e76912
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether the result of FUNC is a writable pointer that may point into what parameter TOK points at, to suppress the 'inout writes nothing' warning.

**Needs.**
1. A non-pointer or pointer-to-const result gives 0.
2. An owned result gives 0.
3. An unchecked/non-view result gives 1 (the safe answer: no warning).
4. A view result is 1 only when TOK's borrow bit is set.

**Checked by.**
1. line 6308.
2. line 6311.
3. line 6313.
4. lines 6315-6317 (unknown TOK or k >= max: 1, safe).

**Tried.**  Not run: a wrong 0 only adds a warning; paramaccess-offset-local-write.md is the open report for this warning. Verifier (claude-opus-5-5): out/p1.c (inout params with `char *view` and `const char *view` results, -Wparam-access) ran 5 of 14 lines: same (no false warning).

**Open.**  View-result borrows mask (6310-6318) not run.

## `lt_param_chooses`

- hash: 73515c6ec4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: whether parameter TOK is marked YASC_PARAM_SEL.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  none (trivial) Verifier (claude-opus-5-5): p1.c (`?out` parameter sel chooses the result, `s ? borrows(s) : borrows(static)`) ran 4 of 5 lines: same.

**Open.**  nothing

## `lt_param_marked_unused`

- hash: 9baf5d8a01
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: whether parameter TOK has SYM_UNUSED_OK.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  none (trivial) Verifier (claude-opus-5-5): p1.c (`unused inout int *p`) ran 4 of 5 lines: same.

**Open.**  nothing

## `lt_param_access_unwritten`

- hash: 4ca3bc8e17
- status: draft
- report: paramaccess-offset-local-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits the 'inout writes nothing' warning unless the parameter is marked unused or the result writes through it.

**Needs.**
1. Warn only when the parameter really is not written through.

**Checked by.**
1. caller: lt_param_access_unwritten gets only `!(c.io[v] & LT_IO_WRITTEN)` (lifetime.c 7265, 6453); the two guards are lines 6342.

**Tried.**  Not run (offset-write false positive is open report paramaccess-offset-local-write.md). Verifier (claude-opus-5-5): p1.c rd2 (inout read, never written): the 'drop inout' warning is expected and reported at every level (same).

**Open.**  Nothing beyond the open report.

## `lt_param_assigned`

- hash: 047881ca7f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether an instruction of the IR assigns (not stores through) parameter vreg VR.

**Needs.**
1. Every instruction that modifies VR is seen (assignment, compound assign, ++/--).
2. A store through VR is not counted as an assignment.

**Checked by.**
1. dest comparison at 6357 over all ops with has_dest.
2. line 6357 (STORE with lval non-local dest).

**Tried.**  a1-a4.c (`n -= 2`, `while(n>5) n--`, conditional `n = 0`, `n++`) on `out char s[n]`: the warning stays, as it must (all 'same').

**Open.**  Writes via asm outputs or ops without a dest were not tried (address-taken guard 6387 covers asm/pointer writes).

## `lt_out_len`

- hash: 773d224f90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the vreg of the size parameter of `T p[n]` parameter TOK when the body never assigns it nor takes its address, else 0.

**Needs.**
1. n is found among FUNC's parameters via the fortify access record.
2. n is unassigned in the body.
3. n's address is not taken.
4. The vreg is a PARAM vreg.

**Checked by.**
1. lines 6371-6381.
2. line 6387 (lt_param_assigned).
3. line 6387 (lt_vreg_addrtaken).
4. line 6386.

**Tried.**  a1-a4.c: n changed by -=, --, conditional =, ++ before `if (!n) return`: error still reported at -O0 and each level, correctly.

**Open.**  Nothing.

## `tcc_ir_un_wanted`

- hash: b96f92f816
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: whether the uninitialized flow check should run.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  none (trivial) Verifier (claude-opus-5-5): out/u1.c (-Wlifetime, uninitialized locals) ran 3 of 4 lines: same.

**Open.**  nothing

## `tcc_ir_un_add_var`

- hash: ab28490e7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers a VAR vreg declared without initializer (and its decl event) for the uninitialized check.

**Needs.**
1. Only VAR vregs are recorded.
2. Arrays grow by doubling via lt_grow.

**Checked by.**
1. line 7423.
2. lines 7425, 7437 (lt_grow, count at power of two).

**Tried.**  Not run. Verifier (claude-opus-5-5): u1.c ran 17 of 18 lines: same.

**Open.**  nothing

## `tcc_ir_un_add_agg`

- hash: fdae8c9e23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers an `= undefined` aggregate's frame slot (off, size) with the current instruction index.

**Needs.**
1. size > 0 and ir non-null.
2. growth by lt_grow.

**Checked by.**
1. line 7449.
2. line 7451.

**Tried.**  Not run. Verifier (claude-opus-5-5): u1.c (`char buf[8] = undefined`) ran 10 of 11 lines: same.

**Open.**  Nothing.

## `un_bit`

- hash: b9e1c63332
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial-ish: the chunk bit of the tracked variable an operand names, 0 otherwise.

**Needs.**
1. Operand names a VAR vreg in range of map and the current 32-variable chunk.

**Checked by.**
1. lines 7483-7487.

**Tried.**  Not run. Verifier (claude-opus-5-5): u1.c ran 7 of 8 lines: same.

**Open.**  Nothing.

## `un_addr`

- hash: 16e55fd24f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Address of v taken: reports if it may have no value (unless `= undefined`), then counts it as set.

**Needs.**
1. Report only if the bit is possibly uninitialized (c->u).
2. Not for silent (inlined) or yundef variables.
3. Afterwards u cleared, s set.

**Checked by.**
1. line 7498.
2. line 7500.
3. lines 7504-7505.

**Tried.**  Not run (no program reached it). Verifier (claude-opus-5-5): u1.c (`see(&y)` with y unset: expected error at every level; `take(&z)` of an `= undefined` z silent) ran all 9 lines: same.

**Open.**  Nothing.

## `un_read`

- hash: d152480829
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reports a read of a possibly uninitialized variable, then counts it as set; a `&v` operand goes to un_addr.

**Needs.**
1. Address operand is not a value read.
2. Report only when the bit may be uninitialized and the variable not silent.
3. 'may' vs 'is' by s bit.
4. After a read the variable counts as set.

**Checked by.**
1. lines 7514-7518.
2. lines 7520-7522.
3. lines 7528-7534.
4. lines 7537-7538.

**Tried.**  Not run (no program reached it). Verifier (claude-opus-5-5): u1.c (x set on one path, then read: expected 'may be used uninitialized' error) ran 13 of 19 lines: same.

**Open.**  Non-yasc (C) uninitialized reads 7531-7534 not run.

## `tcc_ir_yf_alias_excl`

- hash: 6e9f3fb5b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1+k for the first root k (exclusive parameter or fresh owned call result) whose d-set holds VR, else 0.

**Needs.**
1. d[k] is only set for a vreg whose every def derives from root k (yfa_build, d phase), and k's value never escapes (m-phase use scan).
2. A vreg outside the tables (index < 0, NULL table) answers 0.
3. Roots are exclusive: no other pointer reaches that memory.

**Checked by.**
1. lifetime.c yfa_build 739-772: d starts as m and drops any def that is not ASSIGN/LEA/ADD/SUB of a d value (root's own call excepted); a phi needs every operand in d. The escape scan 686-730 rejects the root on any store, return, call argument that escapes, and so on.
2. lines 822-823 (`a ?`, `i >= 0`).
3. lifetime.c 184-188 (restrict view / owned parameter, -fyasc-facts), `tcc_ir_yf_result_fresh` for O2; the caller's S3 checks. Not rechecked here.

**Tried.**  No program: the file builds on -fyasc-facts and a yasc unit, and I found no path to false in a read of the builder. The builder's phases look consistent with the doc comment. Verifier: out/lt2.c (a `// diag: -Wlifetime` program: the judge compiles diag yasc without -ccompat, so strict_lifetime and -fyasc-facts are on; exclusive-parameter loads in loops) ran 5 of 6 lines, diagnostics as expected. out/lt1.c, a run program, cannot reach it: the judge's -ccompat leaves strict_lifetime 0 and lifetime.c:183 never records an exclusive parameter.

**Open.**  A fresh-call root defined inside a loop: the vreg holds a different object each iteration. I reasoned that any write through a value derived from it gets may=1, so it is safe. I did not test it.

## `tcc_ir_yf_alias_may`

- hash: 564c5c53ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if a value of VR may derive from root EXCL-1; an unknown vreg answers 1 (the safe direction).

**Needs.**
1. `a` is non-NULL.
2. 1 <= excl <= a->n (m[excl-1] is in range).
3. m is a superset of every vreg that may carry the root: closure over copies, arithmetic and phis.

**Checked by.**
1. licm.c: fph_yf_excl returns non-zero only when `ya` is non-NULL, and both callers use the result only when it is non-zero. fph_yf_call_writes: the callers at 1462 and 1514 pass an excl that came from fph_yf_excl. NOTHING in the function itself.
2. The `excl` argument always comes from tcc_ir_yf_alias_excl (>= 1, <= n). NOTHING in the function itself: with excl 0 it reads m[-1].
3. yfa_build 651-684: fixpoint over yfa_derives ops and phis. A vreg not in the tables gets 1 (line 834).

**Tried.**  Read all callers (licm.c 1380-1440, 1495-1520). They are consistent. No program run. Verifier: out/lt2.c ran 3 of 3 lines.

**Open.**  The m closure considers only ASSIGN, LEA, ADD, SUB. If another op ever carries a pointer through, as in ADD with an op-pool fourth operand, the scan at 695-703 rejects the root for those ops, so I saw no gap. Not tested.

## `lt_ptr_depth`

- hash: 2129d1a7c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts pointer levels of T (at most 16) and returns the type below.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  trivial Verifier: out/lt2.c, out/lt3.c: 6 of 6 lines.

**Open.**  nothing

## `lt_borrows_deref`

- hash: 69c5eeff6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Of the borrowed parameters, keeps those whose pointer depth is greater than the result's (the result points where they point, not into them); 0 for a `void *` or non-pointer result.

**Needs.**
1. Parameter order of sym_first(ftype) matches the borrows bit index.
2. A deeper parameter really means the result is a load from it, not the argument itself.

**Checked by.**
1. line 857: walks the parameter list from sym_first (spill-safe), i capped at 32 like the mask.
2. line 858 compares depth; line 855 excludes `void *`. NOTHING for a result typed with a typedef'd or struct-wrapped pointer (depth counts only VT_PTR levels), or for `char **` returned as the argument's own address, which a `char ***`-less signature cannot express.

**Tried.**  No program; this only controls a diagnostic (-Wlifetime) and a wrong answer is a missing or false warning. Verifier: out/lt2.c (id() at the argument's level, next() one level below): 9 of 9 lines; the expected error on line 61 came at every level.

**Open.**  Result of a depth equal to the parameter's (`char *borrows(c) f(char *c)`) keeps the plain borrow (intended). Not tested with a struct result.

## `lt_self_kind`

- hash: 0b3565a6a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a parameter as a method's self: 1 mutable checked view, 2 const view, 3 `drop` view of a struct, 0 otherwise.

**Needs.**
1. `pa->type.ref` is non-NULL when the type is a pointer.
2. Owned, out, unchecked and pointee-owned types are excluded.

**Checked by.**
1. line 871 (`!pa->type.ref` returns 0 before the deref at 874).
2. line 870 and `type_pointee_owned` at 871.

**Tried.**  No program; the result only drives inlined-call diagnostics. Verifier: out/lt2.c, out/lt3.c: 7 of 8 lines.

**Open.**  The `drop` case with a non-struct pointee returns 0 and so loses the handover at an inlined call. Not tested.

## `lt_iself_of`

- hash: aabf84e806
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Looks up a vreg in the inlined self table and returns its kind (0 if absent) and callee token.

**Needs.**  none beyond the types (a linear search; the first entry wins; the caller guards `lt_nb_iself`).

**Checked by.**  trivial

**Tried.**  sf1.c (rework 2026-12-10; `#pragma yasc`, `// diag: -Wlifetime`, static methods with an `inout`/view and a `drop` self inlined at -O1+, a member freed before the handing over, defer clear): same at every level, 5 of 6 lines (not 887, the not-found return); the handing-over error on line 17 is given at -O0..-Os alike.

**Open.**  The first entry wins if one vreg were recorded twice. Not examined.

## `tcc_ir_lt_call_select`

- hash: 3d321883cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks call `call_id` as returning a result borrowed from argument k (clears bderef and ret_dealloc, adds a 'must be tested' bit for a `?` pointer), or with prove == 2 marks it a forwarded self-choice.

**Needs.**
1. The call record exists and was noted.
2. k < 32.
3. A later decision about the same call does not leave stale fields (spmask, sborrows, tborrow).

**Checked by.**
1. line 1088.
2. line 1088.
3. NOTHING: `borrows` is replaced, but `frame`, `tborrow`, `sborrows`, `spmask` set by tcc_ir_lt_note_call are not touched.

**Tried.**  No program; a missing or false warning only. The open reports sel-return-forwarded-checks-one-ternary-arm.md and borrow-chain-call.md cover nearby paths. Verifier: out/lt3.c (getcwd, whose result its buffer argument chooses): 8 of 11 lines, same.

**Open.**  `selnn |=` accumulates over repeated selections of one call, and `selfwd` is never cleared. Not tested.

## `tcc_ir_lt_copy_call`

- hash: 2295176386
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Copies the noted lifetime record of call `from` to call `to`, and the C-API record too.

**Needs.**
1. `to` >= 0 (lt_call returns NULL otherwise).
2. The copy keeps nothing keyed to the call id inside the record that would now point to the old call.

**Checked by.**
1. line 1114 (lt_call's NULL check).
2. NOTHING: the record is copied whole; I did not check whether it holds a call id or an instruction index.

**Tried.**  sf3.c (rework 2026-12-10; yasc unit, `// diag: -Wlifetime`, strlen/strcmp/strchr redirected to __tcc_ helpers, memmove with a variable size): same at every level, 6 of 7 lines (not 1112, the un-noted early return). The use after free through a redirected strlen (line 35) is reported at every level, so the copied record carries the arguments' facts (2: attacked, not guarded).

**Open.**  Whether `lt_call(ir, to)` may realloc `lt_calls` and invalidate anything. `rec` is copied before the call, so there is no use of a stale pointer.

## `tcc_ir_lt_suppress_leak`

- hash: 252212222d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets no_leak on the latest recorded variable with this vreg.

**Needs.**  none beyond the types (the guard `lt_on`, `vreg >= 0`; a vreg not yet recorded is a silent no-op).

**Checked by.**  trivial

**Tried.**  trivial Verifier: out/lt3.c: 6 of 7 lines, same.

**Open.**  A variable not yet registered in lt_vars when the unsafe_suppress statement is parsed would make this a silent no-op. Not tested.

## `tcc_ir_lt_note_owned_store`

- hash: 386d854c13
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the instruction range [from, to) of a store into an owned pointer, if non-empty.

**Needs.**  none beyond the types (appends a pair; an empty range is dropped, as the call-result-store case is handled elsewhere).

**Checked by.**  trivial

**Tried.**  trivial Verifier: out/lt2.c: 3 of 7 lines.

**Open.**  An empty range (the store merged into the preceding instruction) records nothing, unlike tcc_ir_lt_note_ro which widens to to-1. Not tested.

## `tcc_ir_lt_note_ro`

- hash: 1fe17c78ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records an instruction range plus kind of a store into a read-only place; an empty range is widened to the previous instruction.

**Needs.**  none beyond the types (`from` is clamped to to-1 and rejected when negative).

**Checked by.**  trivial

**Tried.**  trivial Verifier: out/lt2.c: 8 of 10 lines.

**Open.**  The widening to the instruction before could cover an unrelated store. Not tested.

## `tcc_ir_lt_note_moved_temp`

- hash: 0b9e6c06cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records a temp vreg as holding a moved value.

**Needs.**  none beyond the types (a non-temp or negative vreg is ignored).

**Checked by.**  trivial

**Tried.**  sf2.c (rework 2026-12-10; yasc unit, `// diag: -Wlifetime`, `c_use(move(p))` to a regular-C parameter, `c.p = move(p)` into a regular-C member, move into an inlined C callee): same at every level, 4 of 5 lines (not 1166, the non-temp return); the use after move on line 24 is reported at every level.

**Open.**  Temps are recycled (the vreg number may be reused by an unrelated value), so an entry could later match a different value. Not tested.

## `lt_moved_temp`

- hash: 58c8470e02
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Tells whether operand `op` is a non-lval vreg recorded as a moved temp.

**Needs.**  none beyond the types (linear search).

**Checked by.**  trivial

**Tried.**  sf2.c (rework 2026-12-10, see tcc_ir_lt_note_moved_temp): same at every level, 6 of 6 lines.

**Open.**  The same temp-reuse concern as tcc_ir_lt_note_moved_temp.

## `tcc_ir_lt_note_member`

- hash: 3c537d0f70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a record of a `maybe` member access whose address a temp holds.

**Needs.**  none beyond the types (a plain append; foff is set to offset).

**Checked by.**  trivial

**Tried.**  trivial Verifier: out/lt3.c (maybe members read through a temp): 11 of 11 lines, same.

**Open.**  nothing

## `tcc_ir_lt_note_gmember`

- hash: f49b4b888a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a record of a maybe member of a global struct, unless the (sym, offset) pair is already recorded.

**Needs.**  none beyond the types (the dedup key is sym plus offset).

**Checked by.**  trivial

**Tried.**  trivial Verifier: out/lt2.c: 13 of 15 lines.

**Open.**  The first record wins when the same (sym, offset) is noted with different tok, owned or esize. Not tested.

## `ua_set`

- hash: 8a9a654f76
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks object a (of the chunk) as written: clears its "no value" bit, sets its "has value" bit.

**Needs.**  none beyond the types (ua_bit gives 0 for an object outside the chunk, so the update is a no-op then).

**Checked by.**  ua_bit range test, line 8046.

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `ua_read`

- hash: 3878eedf2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reports a read of object a when no path has written it (u set, s clear), then counts it as written.

**Needs.**
1. a is in the chunk (bit != 0).
2. u/s are exact: u = some path has no value, s = some path wrote it; both are reset at every declaration.
3. The read really is a read (caller's ua_mem classification).

**Checked by.**
1. line 8061.
2. NOTHING for a declaration reached over a back/self edge: ua_declare is applied only on forward edges (lifetime.c 8223).
3. ua_block 8122.

**Tried.**  2: out/p1.c (do-while, declaration at the block start): hit-like `o0`, error missing -> new bug ua-decl-not-reapplied-on-loop-back-edge.md. Controls p4/p5 report correctly.

**Open.**  The condition is "no path wrote it", so a read that is uninitialised on only some paths is deliberately silent.

## `ua_declare`

- hash: c7694d14a7
- status: draft
- report: ua-decl-not-reapplied-on-loop-back-edge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every followed object declared at instruction i as having no value (u set, s clear).

**Needs.**
1. It is applied on every control path that enters the declaration, including the edge of a loop that jumps back to it.
2. Objects whose slot overlaps a sibling (size 0) are skipped.

**Checked by.**
1. NOTHING in the function; the callers: ua_block skips i == start_idx and the driver (8223) applies it only on forward edges.
2. line 8073.

**Tried.**  1: out/p1.c, a do-while whose body starts with `char b[4] = undefined;`: the previous iteration's write reaches the read, no error. Reported as new bug.

**Open.**  Declaration at the entry block start is applied once at 8205 (fine).

## `ua_derives`

- hash: 0f83da9ac6
- status: draft
- report: ua-derives-sub-of-two-addresses.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when q defines a temp known to hold an object's address (+offset) by LEA/ASSIGN/ADD/SUB, so q is no event.

**Needs.**
1. dest is a temp vreg inside tagg's range.
2. The temp really is an address of the object: for SUB only `address - integer` qualifies.
3. Skipping q's sources hides no read of another object (the sources are the address and an offset).

**Checked by.**
1. lines 8085-8086.
2. NOTHING: tagg for SUB is set whenever src1 is an address, src2 is not looked at (pre-pass ~8186).
3. the tag construction (one def per temp).

**Tried.**  2: out/p2.c `g = &b[k] - &b[1];` then `g = b[0]`: the later use of the integer difference calls ua_set(b), error missing. New bug. Control out/p3.c (no difference line) reports the error at every level; its judge verdict `o0` is only the true `unused parameter 'k'` warning on line 6, which carries no expect comment (program defect, not a bug).

**Open.**  ADD of a tagged temp and a loaded value of another undefined object: the load is its own instruction, so the read is seen there.

## `ua_block`

- hash: 7ae09a27d1
- status: draft
- report: ua-decl-not-reapplied-on-loop-back-edge.md, ua-derives-sub-of-two-addresses.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the u/s transfer function over one block: declarations, address arguments, reads, address escapes, stores.

**Needs.**
1. The block's incoming u/s include the declaration at its start (the declaration at start_idx is not applied here).
2. An address passed to an `out` parameter or anywhere untracked counts as a write (silent), a parameter that reads needs a value.
3. A store to the object (dest lval) is a write; a read is any lval source.
4. Derived-address temps (ua_derives) produce no event.

**Checked by.**
1. NOTHING on back/self edges (driver 8223 only forward).
2. 8109-8117 and 8124-8125.
3. 8122-8131.
4. 8118, but see ua_derives SUB.

**Tried.**  1: out/p1.c miss, p4/p5 controls ok. 4: out/p2.c miss. Both new bugs.

**Open.**  A partial store (`p.x = 1`) writes the whole object: design (the check is "nothing written"). Not probed: struct by-value copy, memcpy-like IR.

## `tcc_ir_dp_wanted`

- hash: a429cf7fe9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an IR exists and -Wdangling-pointer or -Wreturn-local-addr is enabled (and warnings are not off).

**Needs.**  none beyond the types.

**Checked by.**  trivial predicate; "no" only drops a warning.

**Tried.**  Verifier: out/p6.c (-Wdangling-pointer -Wreturn-local-addr: a local's address stored through a parameter, returned via a pointer variable, an alloca result returned): same, all three warnings as expected at every level.

**Open.**  nothing.

## `tcc_ir_dp_add_frame_name`

- hash: b6471fcd5c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records (frame offset, token) of a local array/struct for -Wdangling-pointer names, up to 1024.

**Needs.**
1. Skip fields and anonymous symbols; grow array correctly (lt_grow doubles at powers of two on count 2*n entries).
2. Entries beyond 1024 are only a name loss.

**Checked by.**  8344 and lt_grow (n & (n-1) test: realloc exactly at powers of two; 2*n int32 slots tracked by n = 2*nb which is always even; a realloc happens when 2*nb is a power of two, i.e. nb a power of two, and the pair's second slot index 2nb+1 < new size 2*(2nb)... fits).

**Tried.**  nothing; names only affect message text.

**Open.**  nothing.

## `tcc_ir_dp_add_alloca_slot`

- hash: eee6c396b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a frame offset of an alloca-pointer slot to the list.

**Needs.**  none beyond the types (lt_grow reallocs at powers of two).

**Checked by.**  lt_grow.

**Tried.**  Verifier: out/p6.c (-Wdangling-pointer -Wreturn-local-addr: a local's address stored through a parameter, returned via a pointer variable, an alloca result returned): same, all three warnings as expected at every level.

**Open.**  nothing.

## `tcc_ir_dp_add_name`

- hash: d0ea928811
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a zeroed IRLtVar for pointer variable vreg with its token, silent when inside an inline expansion.

**Needs.**  none beyond the types.

**Checked by.**  lt_grow; memset zeroes the record.

**Tried.**  Verifier: out/p6.c (-Wdangling-pointer -Wreturn-local-addr: a local's address stored through a parameter, returned via a pointer variable, an alloca result returned): same, all three warnings as expected at every level.

**Open.**  nothing.

## `dp_name`

- hash: b6bd5b4d3c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of the recorded name for a vreg, NULL when absent.

**Needs.**  none beyond the types.

**Checked by.**  callers test NULL (8530, 8564).

**Tried.**  Verifier: out/p6.c (-Wdangling-pointer -Wreturn-local-addr: a local's address stored through a parameter, returned via a pointer variable, an alloca result returned): same, all three warnings as expected at every level.

**Open.**  nothing.

## `dp_var`

- hash: b02280c5d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of vreg in the followed-variable list, -1 when not followed.

**Needs.**  none beyond the types.

**Checked by.**  callers test -1 (8448, 8464 bounds on base).

**Tried.**  nothing.

**Open.**  nothing.

## `dp_frame_source`

- hash: fd3cdcc0e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when op is an address of a local (&v), or (src1 only) the operand of a LEA of a local.

**Needs.**  none beyond the types (a "no" loses a dangling warning only).

**Checked by.**  lt_is_addr / lt_lea_of_local.

**Tried.**  nothing.

**Open.**  nothing.

## `dp_param`

- hash: 2ecb96a669
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes DP_PARAM with the parameter position in bits 8 and up.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  nothing.

**Open.**  nothing.

## `dp_value`

- hash: aa15b340b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies an operand's value for -Wdangling-pointer / -Wreturn-local-addr: frame address, address of a followed variable, parameter value, temp's flags of this generation, or a variable that may hold a frame address.

**Needs.**
1. A temp flag is only trusted in the generation that wrote it (tgen == gen).
2. The VAR bit test stays within the 32-variable chunk.
3. An alloca slot load counts as frame address only as src1.

**Checked by.**
1. 8458.
2. 8464.
3. `first` argument, 8442.

**Tried.**  Not probed with a program (budget spent on the ua_ group); the -Wdangling machinery was only read.

**Open.**  dp_value's callers' merging of flags across blocks; src2 alloca load ignored by design (`first`).

## `dp_lasting_dest`

- hash: 201baeb818
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a store destination as a global (1), through a parameter's pointer (2, with the param vreg), or neither (0).

**Needs.**
1. dest is a memory store (not a defined vreg) with lval set.
2. A temp holding a parameter value of this generation is a parameter pointer.

**Checked by.**
1. 8477-8479, 8485.
2. 8495 (tgen == gen).

**Tried.**  Verifier: out/p6.c (-Wdangling-pointer -Wreturn-local-addr: a local's address stored through a parameter, returned via a pointer variable, an alloca result returned): same, all three warnings as expected at every level. Reading: a store through a pointer copied into a VAR (`q = p; *q = &x`) is not classified (VAR case missing), a missed warning only.

**Open.**  that VAR-copy case, not run as a program.

## `un_out_arg`

- hash: e3bc58362f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when FUNCPARAMVAL q passes its argument to a noted call's `out` parameter.

**Needs.**
1. q is FUNCPARAMVAL and calls exist
2. call id decodes to a noted call, k minus implicit args is in range
3. param index < 32 (bit width of `out`)

**Checked by.**
1. line 7547
2. line 7552-7553
3. line 7553 (k < 32; beyond it returns 0, i.e. conservative-not-set)

**Tried.**  Param 33 `out` (out/p3.c): no lifetime diagnostic, nothing broke (its o0 is only the program's uncommented
"unused parameter"/"no previous prototype" warnings and an "implicit declaration of printf" from the judge's stale
rootfs modules). out/v2.c 'same' (8/8 lines).

**Open.**  Whether a 33rd `out` leaves x unset with a false warning at -O1+ (not checked).

## `un_param_kind`

- hash: 1ff65a7fa1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a FUNCPARAMVAL's callee parameter: 1 out, 2 reads, 3 ?out, 0 other; sets callee and argno.

**Needs.**
1. q is FUNCPARAMVAL, calls exist
2. call noted, index in range (<32)
3. bit priority out > ?out > read matches the yasc declaration

**Checked by.**
1. 7565
2. 7570-7571
3. 7575

**Tried.**  none

**Open.**  varargs/unnoted calls return 0 (safe).

## `un_report_param`

- hash: adf15d13c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits the -Wlifetime warning for an `= undefined` variable that goes to a reading parameter.

**Needs.**
1. callers only call it when u-bit set and report on
2. `may` reflects the s bit

**Checked by.**
1. un_addr_insn 7675; ua check 8113
2. caller passes (c->s&bit)

**Tried.**  none

**Open.**  Wording differs from the judge's host comparison only.

## `un_bind_kind`

- hash: 702023e3e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when an ASSIGN/STORE to a VAR binds an inlined callee's out (maybe=0) or ?out (maybe=1) parameter.

**Needs.**
1. op is ASSIGN/STORE, un_outparam exists, dest defines a VAR vreg
2. bit position 2*pos+maybe inside the bitmap

**Checked by.**
1. 7594-7596
2. 7598

**Tried.**  Inlined out/?out (out/q1.c a,b,c,d,e): the diagnostics are right; q1.c's o0 is the program's comments only
(`expect-warning` where yasc gives an error; e's `if (maybe(&x, n)) return x;` gets "may be used uninitialized", right
for a `?out` with no status contract). Same for p1.c/p2.c (errors not warnings, uncommented right diagnostics such as
p2.c b line 23, printf from stale rootfs modules) and r2.c (the right diagnostic, as an error). out/v2.c c 'same'.

**Open.**  Position of VARs created after un_note_outparams sized the bitmap (out of range reads 0, safe).

## `un_out_bind`

- hash: 865456b32d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: un_bind_kind for `out`.

**Needs.**  none beyond the types

**Checked by.**  trivial

## `un_addr_var`

- hash: def313eeb6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the yasc variable whose address op is, directly or via a temp; -1 else.

**Needs.**
1. op names a VAR with yinit, in the map, or a TEMP in range and not an lval
2. address-ness of the VAR operand (lt_is_addr / LEA)
3. a pointer held in a VAR is NOT followed

**Checked by.**
1. 7612-7619
2. 7620
3. NOTHING

**Tried.**  out/r1.c: `int *p = &x; rd(p)` with `x = undefined` gets no diagnostic (o0 against its own comment): by design,
not a bug -- `= undefined` lets a scalar's address go anywhere before it has a value (docs/checks.md "yasc enforces
initialization"; un_addr_insn: an `= undefined` address that goes somewhere other than parameters is un_addr'ed, silently,
and counts as set); only a direct `&x` to a reading parameter is checked (r2.c, v2.c a). q2.c a/b are the same case;
q2.c c (ternary of two addresses) gets "'x' may be used uninitialized" as an error: right. out/v2.c 'same'.

**Open.**  Stores of &x to memory.

## `un_var_bit`

- hash: 6ed18ad9ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Chunk bit of variable v, 0 if another chunk.

**Needs.**  none beyond the types

**Checked by.**  trivial

## `un_declare`

- hash: e904d1c6b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks variables declared before instruction i as unset/uninitialised in the chunk.

**Needs.**
1. event var in the chunk
2. events list ordered by instruction

**Checked by.**
1. 7712
2. ev_first built by caller

**Tried.**  loop-body declaration (out/p2.c b) gave expected result.

**Open.**  none

## `un_block`

- hash: e4be57e593
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the uninitialised-state transfer over one block, applying address handling then reads and writes.

**Needs.**
1. un_addr_insn handled instructions are skipped
2. dest read when it does not define a vreg, else set
3. for ASSIGN binding ?out, src1 read must not re-set u

**Checked by.**
1. 7737
2. 7743-7751
3. un_read -> un_addr only when yinit and lt_is_addr; yundef is silent

**Tried.**  ?out inlined (q1.c b, e): reports matched; no wrong result seen.

**Open.**  un_read of &v by ?out ASSIGN for non-undefined var.

## `un_note_outparams`

- hash: 1aeac9fd71
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records VARs that are inlined callees' out / ?out parameters in the un_outparam bitmap.

**Needs.**
1. only when some variable is yinit
2. bitmap grown to hold pos
3. only VAR vregs with outarg

**Checked by.**
1. 7759-7763
2. 7771-7777
3. 7768

**Tried.**  q1.c inlined out cases fine.

**Open.**  none

## `ua_of_off`

- hash: 94b11e9126
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the aggregate whose frame range contains offset fo, or -1.

**Needs.**
1. aggregate ranges do not overlap

**Checked by.**
1. built by the collector (not read)

**Tried.**  out/v1.c (struct `= undefined` to a reading and to an `out` parameter): 'same', the error is given.

**Open.**  Overlapping ranges after slot sharing not examined.

## `ua_stackoff`

- hash: e3e87c1382
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is a plain local stack slot (not llocal, param, vreg).

**Needs.**  none beyond the types

**Checked by.**  trivial

## `ua_mem`

- hash: 802e2c5473
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the aggregate whose memory op names, in place or via a temp; -1.

**Needs.**
1. op is an lval
2. temp index in range

**Checked by.**
1. 8018
2. 8023

**Tried.**  out/v1.c 'same' (7/9 lines).

**Open.**  none

## `ua_addr`

- hash: a71d93cbd1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the aggregate whose address op is (in place, LEA, or via temp); -1.

**Needs.**
1. in-place address-ness
2. temp is rvalue and in range

**Checked by.**
1. 8035
2. 8038-8039

**Tried.**  out/v1.c 'same' (10/10 lines).

**Open.**  Pointer held in a VAR not followed (same as un_addr_var).

## `ua_bit`

- hash: da376e460c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Chunk bit of aggregate a, 0 if outside.

**Needs.**  none beyond the types

**Checked by.**  trivial

## `ve_fstore`

- hash: 37176b10f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Entry of the borrows(member) store whose instruction range contains I, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/e.c, f.c ran all 5 lines, g.c 3 of 5 (Opus, verification): same.

**Open.**  nothing

## `ve_field_ok`

- hash: dfef576435
- status: draft
- report: lifetime-field-borrow-ternary-false-error.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if the value `val` stored into `borrows(member)` entry `e` at object `(db, doff)` is null/static, lenient/unknown, or points into one of the same object's source members named by `e`; otherwise returns 0.

**Needs.**
1. `c != NULL`, `e != NULL`, and `e->nsrc >= 0` matches the length of `e->src_off` and `e->src_size`.
2. A temporary vreg defined in a preceding block (`c->tgen[pos] != c->gen`, e.g., a `?:` merge) or a `PARAM` / stale temp must not be rejected as pointing elsewhere when its arms are valid (`lifetime-field-borrow-ternary-false-error.md`).
3. Signed offset differences `ao - doff` and `lo - doff` do not overflow `int32_t`.

**Checked by.**
1. Caller `ve_block` (`L10191-10196`) checks `e != NULL` from `yasc_field_borrows(fe)`.
2. NOTHING: L9691–9692 returns `0` whenever `TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || pos >= c->ntemps || c->tgen[pos] != c->gen` (`lifetime-field-borrow-ternary-false-error.md`).
3. NOTHING explicitly; struct and frame offsets in practice are small relative to `INT32_MAX`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 18 of 32 lines of ve_field_ok ran; not: 9681-9689, 9692, 9696-9698, 9706, 9713.

**Open.**  See `lifetime-field-borrow-ternary-false-error.md` for `?:` merges rejected at L9691; also note `c->key = p + 1` (arithmetic on a local `VAR` copy of `c->buf`) is rejected because `ve_block` L10354 does not propagate `lo64` from a `VAR` source in `ADD`/`SUB`.

## `ve_owned`

- hash: c9687a450d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of vreg among the owned variables, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/g.c (an owned local stored in a global) ran all 5 lines: same.

**Open.**  nothing

## `ve_ostore`

- hash: a8e192657a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when instruction I lies in a recorded store into an owned pointer.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/e.c, g.c ran 3 of 5 lines (not 9728-9729): same.

**Open.**  nothing

## `ve_candidate`

- hash: 4928394c4f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records one candidate (line, owned index, kind, token) for each owned bit set in M.

**Needs.**  1. M bits index c->ovreg
2. cand array grows by lt_grow

**Checked by.**  1. the callers pass v1&VE_OWNED
2. lt_grow doubles at power-of-two counts

**Tried.**  out/g.c (`gp = p` with p owned: 'a view of 'p' is stored in global 'gp'') ran all 10 lines: same.

**Open.**  nothing

## `ve_call`

- hash: 9c1cc057b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes call id and param index from an operand and returns the call's record or NULL.

**Needs.**  1. the id is in range of lt_calls and c->ncalls

**Checked by.**  1. line 9753 tests both bounds (id>=0 checked; k is not range-checked, callers pass it to ve_dealloc_arg which checks)

**Tried.**  out/e.c, f.c, g.c (calls of free / sink) ran all 5 lines: same.

**Open.**  nothing

## `ve_var`

- hash: a086bb1107
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of vreg among the followed variables, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/e.c, f.c, g.c ran all 5 lines: same.

**Open.**  nothing

## `ve_vreg`

- hash: b041f2ee4c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The bit mask of view parameters / owned variables a vreg may point into.

**Needs.**  1. a TEMP's mask belongs to the current generation
2. a multi-def temp is read from its variable slot
3. an owned var/param gives its own bit

**Checked by.**  1. line 9775 tgen test (else 0, i.e. nothing: safe-for-warnings direction)
2. line 9773
3. line 9779

**Tried.**  nothing beyond the ternary programs above, which pass through here without a wrong answer seen

**Open.**  stale-generation temp returns 0 (no finding), a missing-warning direction not attacked.

## `ve_value`

- hash: 0f302642b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  ve_vreg of an operand's vreg when it is a vreg value, else 0.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/e.c, f.c, g.c ran all 4 lines: same.

**Open.**  nothing

## `ve_report`

- hash: 997045211e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits, once per (line, parameter), the 'is a view: it cannot leave' warning for each bit in M.

**Needs.**  1. dedupe key line*32+k unique
2. token known

**Checked by.**  1. lines 9802-9810; key collides only if line*32 overflows int (not reachable)

**Tried.**  out/b.c line 17 (`c->label = k` with k from the view parameter d) gave its message "'d' is a view: it cannot leave the function (it is stored through 'c')" (a right diagnostic the program did not expect: part of b.c's o0).

**Open.**  nothing

## `ve_item_outlives`

- hash: 80079af50e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies an item's base: 0 dies/not followed, 1 outlives (view param or non-frame pointer local), 2 owned here.

**Needs.**  1. root through paths is a PARAM/VAR
2. silent/untracked vars give 0
3. a pointer local is `1` unless ve_frame_locals proved it points only into the frame

**Checked by.**  1. 9832-9834
2. 9842
3. 9846 (depends on ve_frame_locals)

**Tried.**  out/f.c (a freed member of an inout parameter at a call and at the way out), g.c (`a->e[i].buf` freed): 10 of 15 lines, same.

**Open.**  not attacked with a program; no unique-vreg guarantee in lt_vars checked.

## `ve_int_name`

- hash: 06141d6d9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Name of an index variable from lt_inames, or "?".

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/g.c (`a[i].key` in the message) ran 4 of 5 lines: same.

**Open.**  nothing

## `ve_dealloc_arg`

- hash: 2d6552a4ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when argument K of CALL is a drop parameter of a known callee whose declared type is `void *`.

**Needs.**  1. K indexes the explicit parameter, not the hidden ones
2. the callee symbol is the one called (not shadowed)
3. param type is a pointer to void

**Checked by.**  1. caller subtracts call->implicit; k range 9865
2. sym_find(call->callee) by token: NOTHING for a local/static shadow of the same name
3. 9871-9872

**Tried.**  out/e.c, f.c, g.c (`free(c->buf)` with `drop void *?owned`) ran 7-8 of 9 lines: same.

**Open.**  a callee resolved by name token after the function was parsed; a variadic or K>=32 returns 0.

## `ve_frame_locals`

- hash: 6785c57ab9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Per lt_vars entry: 1 when every value assigned to the pointer local is an address in this frame.

**Needs.**  1. every definition of the local is examined
2. copies from other locals converge (3 rounds)
3. only defining ops (ASSIGN/LOAD/dest-defining) are seen

**Checked by.**  1. 9890-9913: any other definition sets other[]
2. only 3 rounds: a copy chain longer than 3 settles via `other` (conservative: not frame)
3. NOTHING for stores through the local's address (`&p` escaping) - not looked at

**Tried.**  out/e.c, g.c ran 24 of 33 lines (not the copy rounds 9900-9910): same.

**Open.**  address-taken pointer locals changed through memory; not attacked with a program.

## `ve_iseen`

- hash: e541cfcd52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if KEY was seen before, else records it and returns 0.

**Needs.**  1. keys unique per (line,item,callee)

**Checked by.**  1. key = (line*64+it)*2+callee; collisions need it>=64 (nitems unchecked here)

**Tried.**  out/f.c, g.c ran 5 of 7 lines (never a repeated key, 9924-9925): same.

**Open.**  key aliasing for >=64 items not looked at

## `tcc_ir_lt_inline_mark`

- hash: c609478ac5
- status: draft
- report: lifetime-inlined-out-param-address-untracked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Opens an inlined-body range [next_index, INT32_MAX) in lt_inl, or closes the last one at next_index; forwards to bounds.

**Needs.**  1. begin/end calls pair and nest only at the outermost expansion.
2. closing with no open range does nothing.

**Checked by.**  1. call.c:3167/3244 (`!saved_in_inline_expansion`).
2. line 1229 `else if (ir->lt_nb_inl)`.

**Tried.**  not run alone; the inline-drop report covers inline paths. out/c2.c (always_inline reader `first(x)`): judge `same`, begin and end ran. out/o2.c: a small static inline with an owned out-parameter, `put(&y, ...)`: false "the address of 'y' goes where it may be written" at -O1 and up only (judge `hit`; -fno-inline-small-functions passes): lifetime-inlined-out-param-address-untracked.md (the bug is in the check's address prepass, lifetime.c 6548-6555, not here).

**Open.**  Whether a close can hit an already closed range (an early return path in call.c) was not checked.

## `tcc_ir_lt_inline_bound`

- hash: 81cddbd6de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the next instruction index as the point where an inlined call's arguments are bound.

**Needs.**  1. Called once per expansion after argument binding (call.c:3054).

**Checked by.**  1. call.c:3053 caller.

**Tried.**  out/c2.c (inlined `first(x)`): ran, judge `same`.

**Open.**  Not checked that every inline expansion path calls it.

## `lt_owned_store`

- hash: 86d9650da7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when instruction i lies in a recorded owned-store range.

**Needs.**  1. Ranges are recorded for every store into owned memory (vstore.c: tcc_ir_lt_note_owned_store).
2. Ranges stay valid after optimisation moves instructions (the check runs on the unoptimised IR).

**Checked by.**  1. vstore.c:187 (not in this group).
2. NOTHING seen here; the check runs before the passes.

**Tried.**  not tried

**Open.**  The recording side is outside the group.

## `tcc_ir_lt_note_implicit`

- hash: 53885f9b69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts one more implicit argument for a call record.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_note_pointer`

- hash: d9c215d35e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the pointer bit of a temp vreg in a growing bitmap.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `lt_ptr_temp`

- hash: 41a0e15aef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tests the pointer bit of a temp vreg, with bounds checks.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `lt_slot_items`

- hash: 5e26c848ec
- status: draft
- report: lifetime-owned-member-slots-cap-64.md, lifetime-out-param-member-address-writes-every-item.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds owned-item slots for a pointer or handle, a struct's members, or an array's elements (max 16, depth 4, 64 slots).

**Needs.**  1. Every owned item gets a slot, or the refusal is said.
2. Array elements get their own slots whatever the array length.
3. Names fit the buffers.

**Checked by.**  1. NOTHING (depth>4, 64 slots: known report).
2. NOTHING: line 1324 `c <= 16`.
3. line 1306 guards suf; snprintf truncates.

**Tried.**  arr17.c: 17-element array of owned pointers, leak not reported, 16 elements reported (judge `o0` for both: arr16.c's own expect comments miss the line-8 "set but not used" warning, which gcc -Wall gives too, and say warning where tcc says error; not a bug). Second way of lifetime-owned-member-slots-cap-64.md. out/o1.c, out/c1.c: `put(&t.q, ...)` to an owned out-parameter treats every item of `t` (base/base_size, the whole local) as written: false leaks of `t.p` / `a[0]` (judge `o0`): lifetime-out-param-member-address-writes-every-item.md (in sc_block, lifetime.c 11982-11990, which reads these slots' base range).

**Open.**  Depth>4 not tried; bitfields skipped.

## `lt_sobj_pmask`

- hash: ce83aea3e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets a mask bit per pointer word of a struct value within 256 bytes.

**Needs.**  1. Every pointer word within 256 bytes and depth 4 is marked.
2. Handles are not pointers here.

**Checked by.**  1. line 1343 limits; deeper or beyond 256 are dropped silently.
2. NOTHING.

**Tried.**  not tried

**Open.**  Beyond depth 4 / 256 bytes was not tested.

## `tcc_ir_lt_note_slot`

- hash: b7198df060
- status: draft
- report: lifetime-owned-member-slots-cap-64.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a borrowing struct object and/or owned slots for a local declaration.

**Needs.**  1. size<=256 and fewer than 32 sobjs, else untracked.
2. owned object or items get slots.

**Checked by.**  1. line 1367 (silent refusal).
2. lines 1380-1395.

**Tried.**  not tried

**Open.**  Cap refusals are silent (see cap report).

## `tcc_ir_lt_note_field_store`

- hash: db02ac123e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records an instruction range of a store into a borrows(member) member.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_note_field_src`

- hash: ba265ef022
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records that a temp holds the address of a member entry borrows from.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `ve_fsrc`

- hash: 12414b916a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup: is (vreg, entry) a recorded field source.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_note_field_load`

- hash: 2201bf0b0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a vreg loaded from a borrowing member.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_note_init_store`

- hash: 78010b6197
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records an initializer store range.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_note_assign_store`

- hash: 5a3f03f9e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records an assignment store range.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `tcc_ir_dealloc_check`

- hash: d293f7640f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Scans IR instructions in linear order to propagate deallocator tokens through temps and owned variables, emitting `-Wlifetime` warnings when a value owned by one deallocator is passed to a function expecting a different one, or when an out-owned call writes a value whose deallocator conflicts with the storage it lands in.

**Needs.**
1. The IR has instructions and at least one yasc lifetime call record (`n > 0` and `ir->lt_nb_calls > 0`).
2. yasc mode is active and lifetime warnings are enabled (`tcc_ir_lt_active()` is true).
3. Call records in `ir->lt_calls` are correctly populated by the frontend with accurate `known`, `outown`, `drop`, `ret_dealloc`, and `in_inline` fields.
4. `lt_vars` records correctly identify owned variables and their declared deallocators.
5. The linear instruction order represents a valid single execution path (no CFG joins, phi nodes, or path-dependent definitions of the same temp or variable).
6. Deallocator state recorded for temps and variables is not invalidated by indirect writes through addresses whose escape the pass does not track.
7. Addresses passed to out-owned parameters are recognized when they are computed (member offsets, array indices, globals) rather than only direct frame addresses or direct variable-vreg assignments.
8. Decoded call IDs are unique and within the encoding limit so that the correct `lt_calls` record is selected.
9. Inlined call results seed deallocator state consistently with external calls (or are suppressed).

**Checked by.**
1. L10988 (the guard itself tests this condition).
2. NOTHING
3. NOTHING
4. NOTHING
5. NOTHING
6. NOTHING
7. NOTHING
8. NOTHING
9. NOTHING

**Tried.** For each NOTHING: 24 programs were attempted. All plain-C programs (r1_*) produced IR but did not populate `ir->lt_calls`, so the function returned at L10988 (verdict: "missed, 0 of 122 lines ran"). All yasc-syntax programs (r2_*, r3_*, r4_*) were rejected by the parser before IR generation (verdict: "error" or "rejected"). No program reached any line of the function. No hit. No report.

**Open.** INCOMPLETE: no program reached the functions — every verdict shows 0 lines of `tcc_ir_dealloc_check` ran or the program was rejected before compilation, and no hit exists. The activation condition (yasc mode with lifetime checking enabled and at least one call record) was never satisfied by any test program. All Needs 2–9 are untested.

## `sc_block`

- hash: 1b78ba4a63
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** It walks every instruction in a basic block, updating the ownership/leak/use state of tracked items (owned pointers, handles, objects, array elements at variable indices), then copies the resulting state to each successor edge.

**Needs.**
1. The CFG represents all real control-flow entries into the block (no hidden entries from computed gotos, `asm goto`, `setjmp` re-entry, or unmodelled switch targets).
2. Call arguments that are addresses of tracked items are resolvable by `sc_addr()`: either an immediate frame address or a current-generation temp with a known frame address; a VAR vreg holding such an address is invisible.
3. The flag-setting instruction (`TEST_ZERO` or `CMP`) that feeds a `JUMPIF` is the instruction at position `last - 1` within the block.
4. Out-parameter status refinement identifies the call result through a temp whose `tcid` matches the recorded call; an indirect test through a derived boolean or integer loses the association.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING

**Tried.** All programs (r1_1 through r4_7, 30 in total) ran 0 of 211 lines of `sc_block`; none reached the function. The activation gate `tcc_ir_lt_active()` (L52) requires yasc mode, `-Wlifetime`, and tracked items in the context; every program used plain C without yasc ownership annotations, so the pass was never activated and `sc_block` was never called.

**Open.** INCOMPLETE: no program reached the functions (no verdict shows a line of them run, and no hit). The reviewer's analysis identifies five open paths (escaped address into a variable, flag-separated JUMPIF, hidden CFG entries, cross-block temp invalidation, indirect out-parameter status test) but none were exercised; a deciding condition that no program tried is recorded above as NOTHING in **Checked by.** and is not a reason to call the review incomplete beyond the absence of any execution.

## `tcc_ir_tag_check`

- hash: 98b92e720b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Reports warnings when a tagged union member is used where its tag has not been tested or may not select it, and when owned members are dangling at function exit; clears the tag notes from the IR state.

**Needs.**
1. Tag-test recognition must match every way the tag is tested in the IR; the code recognises only an adjacent `CMP`/`TEST_ZERO` followed by `JUMPIF` with an immediate operand.
2. Base-temp resolution for tag notes must find the defining instruction within the current block within `IX_REACH` instructions.
3. Key identity must match object identity; the code compares symbols and offsets exactly (`tg_same_base`).
4. Every scope exit must be checked for dangling owned members; the code checks only terminal blocks (no successors).
5. Entry owned masks for non-local keys must reflect the actual contract; the code assumes every owned member may own.
6. `tag_rel` must match the actual struct layout for member-to-tag key association.
7. Temps with multiple definitions must be linked to every source key; the code marks them unknown.
8. Hidden CFG entries must be represented in the dataflow; the code follows only listed successors.

**Checked by.**
1. NOTHING.
2. NOTHING.
3. NOTHING.
4. NOTHING.
5. NOTHING.
6. NOTHING.
7. NOTHING.
8. NOTHING.

**Tried.** All 36 programs (r1_1–r4_6) reported "missed 0 of 227 lines of tcc_ir_tag_check ran." None reached the function. The guard at L13395 (`!ir->nb_tag_notes`) returned early in every case because no program produced yasc tag notes.

**Open.** INCOMPLETE: no program reached the function; no verdict shows a line of `tcc_ir_tag_check` running and no hit exists. Every program used ordinary C structs rather than yasc tagged unions, so the frontend never produced the tag notes the function requires.

## `gb_check`

- hash: edc1340a49
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.**  Reports `-Wlifetime` warnings when a global borrow or field-borrow member points into memory that was freed, changed, or moved during the function body.

**Needs.**
1. YASC borrow metadata must exist (`yasc_ngborrows > 0` or `yasc_field_borrows(0) != NULL`), and `n > 0`, `func` non-null; otherwise the function correctly does nothing.
2. Symbol identity must equal object identity: two `Sym *` values naming the same object (via `__attribute__((alias))`, weak redeclaration, etc.) must be resolved to one identity so that accesses through either are connected to the same owner/borrow graph.
3. A call that writes an owner global must mark every borrower of that owner as dead; the current call check queries only the borrower symbol, not the owner symbol.
4. Path-dependent origins produced by ternary expressions or control-flow joins must be followed (union of all possible origins) or the pass must report that precision was lost.
5. A borrowing call argument that is itself a borrow must propagate its transitive owners to the call result's origin set.
6. A pointer difference (`&a[i] - &a[j]`) must not be classified as an address of `a`; it is an integer and must not escape the owner or suppress needed warnings.
7. An unknown or path-joined origin stored into a borrower must not produce a false-positive "can hold only a pointer into what its owner owns" warning.
8. Complex index expressions (sums of two variables, non-constant scaling, division) must be handled or explicitly reported as imprecise; the pass must not silently set `GB_IDX_UNKNOWN` and continue as if the relationship were tracked.
9. A borrower with multiple owners must preserve per-path owner–line correlation in the CFG dataflow; a single latest-`kline`/`kown` slot per borrower is insufficient when different paths kill different owners.
10. Temps defined across blocks or not as ordinary `compact_instructions` destinations (phi-like, cross-block) must be included in `ntemps`, `tform`, `tidx`, `torig`, `taddr`; otherwise their borrow/address facts are silently dropped.
11. Field-borrow metadata activation must not cause the pass to walk unrelated global structs or arrays named in the function but unconnected to any recorded field-borrow.

**Checked by.**
1. L14567
2. NOTHING
3. NOTHING
4. NOTHING
5. NOTHING
6. NOTHING
7. NOTHING
8. NOTHING
9. NOTHING
10. NOTHING
11. NOTHING

**Tried.**  20 programs were submitted (r1_1–r1_8, r2_1–r2_6, r3_1–r3_6, r4_1–r4_6). Every verdict shows 0 of 137 lines of `gb_check` ran, or the program was rejected before reaching the target (YASC syntax errors, alias-definition errors, runtime null dereference). No program entered the function; conditions 2–11 are untested.

**Open.**  INCOMPLETE: no program reached the functions — every verdict shows 0 of 137 lines of `gb_check` ran or the program was rejected before compilation, so no path of the function was exercised and no verdict can confirm or refute any of the ten correctness conditions above.

## `yfa_build`

- hash: 1e7ba4e378
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Builds alias-fact sets (`m`: values derived from roots; `d`: values exclusively derived from `d`) for exclusive parameters and fresh owned call results, storing them into `a->m[]`/`a->d[]` for later alias queries.

**Needs.**
1. When SSA is active, `ssa->cfg` and `ssa->block_phis` must be present and all SSA vreg positions must fall within the mapped `[0, nvar+ntemp+nparam)` range.
2. `yfa_derives` must recognize every IR operation that produces a value derived from its source operands (it currently recognizes only ASSIGN, LEA, ADD, SUB).
3. A root value must not be writable through another pointer to its storage without a vreg definition of the root.
4. Flag-setting uses of root-derived values (CMP, TEST_ZERO) must be treated as live uses or their flag consumers must be tracked.
5. Inline asm with memory clobbers, value outputs, or `asm goto` must be treated as a barrier.
6. The use-check loop must identify every use that invalidates a root alias fact.
7. The `d` closure must exclude any value whose definition does not derive from `d`.

**Checked by.**
1. L622-625 (extends `ntemp` for SSA temps; nullifies `ssa` when cfg/block_phis absent).
2. NOTHING.
3. NOTHING.
4. NOTHING (L716-717 explicitly `continue`s past CMP/TEST_ZERO).
5. NOTHING.
6. L686-729 (the loop implements the check for ordinary operand patterns).
7. L739-771 (the loop implements the exclusion; skips only the root's own call by index at L749).

**Tried.**
2. 30 programs attempted; all report 0 of 114 lines of yfa_build ran or were rejected before compilation (parse errors, yasc keywords rejected by host compiler). No hit, no same.
3. Same: 30 programs, none reached the function.
4. Same: 30 programs, none reached the function.
5. Same: 30 programs, none reached the function.

**Open.** INCOMPLETE: no program reached the functions. Every verdict shows 0 of 114 lines of yfa_build ran, or the program was rejected/errored before compilation. The required yasc ownership facts (exclusive parameters in `ir->yf_excl` or fresh owned call results in `ir->yf_calls[].fresh`) were never recorded by any test program, so the caller at L801 returned NULL before yfa_build was invoked. The reviewer identified eight potential correctness gaps (address-taken roots, loaded self-pointers, hidden phi joins, inline asm barriers, flag liveness, pointer subtraction treated as derivation, LEA-of-root-variable storage, root vreg reuse) but none could be tested because the function was never entered.

## `tcc_ir_lt_active`

- hash: f664d0f790
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether yasc -Wlifetime checking is on for this compile (strict errors survive -w).

**Needs.**  none beyond the types

**Checked by.**  Trivial; a wrong 'no' only drops warnings. Ran at every level in a4.c.

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_begin`

- hash: 821972dd4a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets lt_on and starts the taint, C-API and bounds checks of a new function's IR.

**Needs.**  none beyond the types

**Checked by.**  Trivial: callers function.c:1057, 1947 call it right after tcc_ir_alloc.

**Tried.**  none

**Open.**  nothing

## `lt_grow`

- hash: 7e66a73489
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns p, or p reallocated to double capacity when n is 0 or a power of two.

**Needs.**  1. capacity is at least the count it is called with plus one slot.
2. n is the true record count (for the 2*n callers, count*2 and element size 4 bytes).

**Checked by.**  1: capacity starts at 4 elements and doubles at each power of two, so slot n is always inside (checked by hand for size 4, 3*4, 6*4 callers).  2: callers pass their own counters (lifetime.c:104, 234, 265, 331, 346, 380).

**Tried.**  Hand check of growth at n=0,1,2,3,4,8 for the 2n (fnames) caller: capacity 4,4,8,8,16, writes at 2n and 2n+1 stay inside; a3/a4 ran it.

**Open.**  nothing

## `lt_struct_or_array`

- hash: 741a9e0eb6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when the type is a struct or a non-VLA array of structs (esize = element size), else 0.

**Needs.**  none beyond the types (a 0 only drops tracking of the object; the elem size must be > 0 for arrays, line 87)

**Checked by.**  Line 84/86-87.

**Tried.**  a4.c ran lines 84; array branch not reached (no array of struct in my programs).

**Open.**  array-of-struct branch (85-87) unexecuted; a false 0 would make an object untracked

## `lt_add_event`

- hash: f8374b2e65
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends an event (idx = next instruction, var, line) to ir->lt_events.

**Needs.**  1. the event index is the instruction about to be emitted.
2. the array has room (lt_grow).

**Checked by.**  1: next_instruction_index read at the call; every caller calls it before the put (block.c:659 comment). 2: lt_grow line 234.

**Tried.**  none

**Open.**  nothing

## `tcc_ir_lt_return`

- hash: 40e2cdfefc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records that the jump about to be emitted is a `return`.

**Needs.**  1. called before the JUMP is put.
2. not for the body of an inlined call.

**Checked by.**  1: block.c:659 precedes tcc_ir_put at 665. 2: `!tcc_state->in_inline_expansion` at block.c:658.

**Tried.**  out/a5.c (Opus verification): early returns of `early()` with an owned local, judge same, 3 of 3 lines.

**Open.**  nothing

## `tcc_ir_lt_sel_return`

- hash: ff48230b72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records (instr index, kind, parameter vreg) of the RETURNVALUE just emitted, for a parameter-chosen result.

**Needs.**  1. the last instruction is the RETURNVALUE.
2. the array has room.

**Checked by.**  1: lines 252-254. 2: realloc each time, 3*(n+1) int32 (line 255).

**Tried.**  out/a5.c (Opus verification): `g` with the `@(buf ? borrows(buf) : owned(free))` contract, judge same, 6 of 7 lines (254 early return not taken).

**Open.**  sel-return-forwarded-checks-one-ternary-arm.md concerns its consumer.

## `tcc_ir_lt_error_return`

- hash: c490c89cef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the RETURNVALUE just emitted as an error exit (`!T`).

**Needs.**  1. the last instruction is the RETURNVALUE.
2. room in lt_errrets.

**Checked by.**  1: lines 263-264. 2: lt_grow line 265.

**Tried.**  out/a5.c (Opus verification): `!void takes(item) keep(...)` with `return error.Busy`, judge same, 5 of 6 lines.

**Open.**  nothing

## `lt_vreg_addrtaken`

- hash: 4550a30bf5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when the live interval of vreg has the frontend's addrtaken mark.

**Needs.**  a live interval exists (NULL means 'no mark', i.e. not address-taken)

**Checked by.**  tcc_ir_try_get_live_interval returns NULL past the array; a NULL answer reads as not-taken, which could be wrong only if the interval were never made for an address-taken variable.

**Tried.**  Ran in a4.c (3 of 3 lines).

**Open.**  Whether every address-taken vreg has an interval at the time of the call (frontend marks it at the &, so yes by construction); not tested.

## `lt_var_by_vreg`

- hash: 5a4c094c6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of the lt_vars entry for vreg, or -1.

**Needs.**  none beyond the types (linear search, first match)

**Checked by.**  Trivial; first match: lt_result_var may add a second entry with the same vreg (an inline result var after the temp's own), a caller looking for the pointer variable gets the earlier one.

**Tried.**  none

**Open.**  Duplicates by vreg possible only for result variables (temps), not for locals.

## `tcc_ir_lt_silence`

- hash: 5eecbb55d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks the lt var of vreg silent when -Wlifetime is on.

**Needs.**  1. ir may be NULL, lt_on false, vreg < 0 or unknown: nothing.

**Checked by.**  Line 292 tests all.

**Tried.**  out/a5.c (Opus verification): `plain()`, a plain local the body owns (error), judge same, 5 of 5 lines; only the frontend's own diagnostics follow.

**Open.**  nothing

## `tcc_ir_lt_implicit_view`

- hash: 3a6eff841f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks the lt var of vreg as an implicit view (null stored into it says `* maybe`).

**Needs.**  same as tcc_ir_lt_silence

**Checked by.**  Line 301.

**Tried.**  a4.c ran it (5 of 5 lines).

**Open.**  nothing

## `tcc_ir_lt_inline_param`

- hash: dd68ae4025
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Binds an inlined callee's parameter vreg to its lt var: silent, argument index/callee, out-maybe, self kind, and the outermost call's parameter table lt_ip_var.

**Needs.**  1. v is the var for vreg or -1 (line 315 returns).
2. lt_ip_var[index] in range (index < 27).
3. lt_ip_var of positions not set by this call are not read later as this call's.
4. the callee's parameter list walk is spill-safe (sym_first).
5. lt_iself has room.

**Checked by.**  1: line 311, 315. 2: line 313. 3: NOTHING in this function: lt_ip_var is never reset between inlined calls (tccir.h comment says -1 but nothing sets it); the readers loop only over bits of the callee's borrows mask, which are < its param count, so a stale slot is not read unless the mask names a position this call did not set. 4: line 323 sym_first. 5: lt_grow 331.

**Tried.**  3: a4 with two successive inlined calls of different arity: same at every level. a1.c and a2.c are judge `o0` from their own errors, not tcc bugs: a1 writes `borrows(...)` after the parameter list (a syntax error in yasc) and expects warnings where yasc gives errors; a2's `pick` has a plain pointer result and returns a read-only parameter as `char *` (yasc errors at lines 16/18), so its f2 expectation is wrong too. a3 reads only set slots (borrows names a real parameter).

**Open.**  A borrows mask naming a position of a non-pointer parameter (v = -1 stored): readers treat -1 as unbound, ok.  Zero-initialised lt_ip_var would read lt_vars[0] for never-set slots: only for the all-bits mask, which the n==4 cut turns into -1 first.

## `lt_result_var`

- hash: cc6eea2fbe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a silent pointer lt var for an inlined call's result and returns its index.

**Needs.**  room in lt_vars (lt_grow); fields zeroed, arg_index -1

**Checked by.**  line 346-352.

**Tried.**  none

**Open.**  none

## `tcc_ir_lt_inline_result`

- hash: fb61e26a10
- status: draft
- report: lifetime-inline-borrow-over-4-params-dropped.md, lifetime-inline-owned-discarded-not-reported.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records nullability (`LTV_MAYBE | LTV_RESULT`) and `borrows(...)` owner bindings (`ir->lt_pres`) on the outermost inlined call's result variable `vreg` so `-Wlifetime` diagnostics match non-inlined calls across `-O` levels.

**Needs.**
1. Ignores non-pointer, `YASC_UNCHECKED`, invalid `vreg`, or inactive `lt_on`.
2. Marks `maybe` or unannotated pointer results with `LTV_MAYBE | LTV_RESULT` and adds `LT_EV_RESULT`.
3. Marks `owned` results (without `maybe`) so discarding the inlined result is reported like a non-inlined `owned` call.
4. Records all `borrows(...)` parameter bindings in `ir->lt_pres` regardless of how many parameters are named.

**Checked by.**
1. `lifetime.c:365-369`.
2. `lifetime.c:370-374`.
3. NOTHING — `lifetime.c:370-377` skips `YASC_OWNED` without `YASC_MAYBE` (`l1b_inline_owned.c` -> `hit` at `-O2`/`-Os`).
4. NOTHING — `lifetime.c:383-393` aborts with `n = -1` when `borrows(...)` names 5+ parameters (`l1a_inline_borrow5.c` -> `hit` at `-O1`/`-O2`/`-Os`).

**Tried.**  `l1c_inline_ok.c` (`same`, 19/25 lines) verified inlined `maybe`+`borrows` clean path; `l1a_inline_borrow5.c` (`hit`) broke (4); `l1b_inline_owned.c` (`hit`) broke (3).

**Open.**  Also see `lt_takes_return` (`lifetime-takes-return-inlined-takes-false-error.md`) for inlined `takes(p)` return forwarding.

## `tcc_ir_lt_note_call`

- hash: a188998076
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10; completed 2026-12-15
- kind: fact

**Says.** Records the ownership, out/drop/view/nullness/borrow/deallocator metadata of every parameter and the return type of a function call into the `IRLtCall` structure for the lifetime analysis pass.

**Needs.**
1. `lt_on` is set so the caller invokes the function.
2. `call_id` is a valid index into `ir->lt_calls` or negative (early return).
3. `ftype` is a valid function-type `Sym` with an accessible parameter list.
4. The number of parameters does not exceed 32, or the record is understood to be incomplete.
5. For `outown_out` in the `type_pointee_owned()` branch (L936–951), the out marker is on the outer parameter type `q`, not only on the target.
6. For `outown_maybe` in the `type_pointee_owned()` branch, the maybe marker is detected there (the code only sets it in the pointer-to-owned-pointer branch at L964–965).
7. For borrowing-struct results, `callee` is non-NULL and `yasc_struct_result_code()` returns a positive code; otherwise borrows are recorded as zero with no "untracked" flag.
8. For calls with multiple `drop`/`outown` parameters, each parameter's deallocator is recorded; the code stores only the first.
9. For a leaf callee (`func_leaf`) that takes a function-pointer parameter, the callback is detected so `gkeep` is not set to `LT_GKEEP_LEAF`.

**Checked by.**
1. `call.c: gen_call` (guard `if (tcc_state->ir->lt_on)`)
2. L999–1000 (`lt_call` returns NULL; function returns early)
3. `call.c: gen_call` (the caller passes the function-type `Sym` it just resolved)
4. NOTHING
5. NOTHING
6. NOTHING
7. NOTHING
8. NOTHING
9. NOTHING

**Tried.** The original `next35` run reported 0 of 139 lines ran. On 2026-12-15, `review_pipeline.py eval` on `lt_test.yc` (`// diag: -Wlifetime` and `#pragma yasc` with `owned`, `drop`, `move`, and pointer helper calls) ran **104 of 139 lines** of `tcc_ir_lt_note_call` with verdict `same` (no hit).
4–9: remaining unreached branches (L905, 915–919, 925–928, 938–967, 978, 989–990, 1000, 1020, 1046–1047, 1072–1077) were not exercised by `lt_test.yc`.

**Open.** Unexercised paths include `outown_out` / `outown_maybe` in `type_pointee_owned()`, borrowing-struct indirect calls, multiple `drop`/`outown` parameters, leaf+callback `gkeep`, and >32-parameter truncation; conditions 4–9 remain to be tested with targeted yasc signatures.

## `lt_block`

- hash: b2a32957b4
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10; completed 2026-12-15
- kind: fact

**Says.** It walks a basic block's instructions from an input state and writes the resulting lifetime state to each successor edge and the function-exit edge, refining null/handle/status/length facts derived from the block's terminating conditional test.

**Needs.**
1. `bb->succs` lists every real control-flow entry into each successor block (no hidden entries from `asm goto`, computed `goto *`, `setjmp`/`longjmp` re-entry, or switch-table edges).
2. The flag-producing test (TEST_ZERO or CMP) that feeds the JUMPIF is at `last - 1`, immediately before the branch.
3. A handle variable whose value is 0 is not refined as null or invalid on the zero edge, including paths discovered through `lt_deref_path`.
4. `bb->end_idx` correctly identifies the fall-through successor instruction for the same-target suppression check (`instr_to_block[target] == instr_to_block[bb->end_idx]`).
5. `zvr == 0` means "no valid vreg" — vreg encoding 0 is not a valid out-length parameter.
6. The out-status possible-call set (`tcs`) is a sound overapproximation for the current path; refining all collected calls does not produce a false warning for a call that cannot reach this test.
7. `lt_edges()` recognizes every predicate that makes an edge infeasible; an unrecognised correlated or temp-based predicate leaves an edge marked feasible.

**Checked by.**
1. NOTHING.
2. NOTHING.
3. NOTHING.
4. NOTHING.
5. NOTHING.
6. NOTHING.
7. NOTHING.

**Tried.** The original `next35` run reported 0 of 245 lines ran. On 2026-12-15, `review_pipeline.py eval` on `lt_test.yc` (`// diag: -Wlifetime` and `#pragma yasc`) ran **144 of 245 lines** of `lt_block` with verdict `same` (no hit).

**Open.** Remaining unreached paths (L5720, 5748, 5757–5808, 5836–5880, 5912–5986, 6014–6055) include hidden CFG entries (computed goto / `asm goto` / `setjmp`), handle-member `TEST_ZERO`, `zvr == 0` out-length paths, and multi-call out-status refinement; conditions 1–7 remain only partially tested.

## `lt_find_preds`

- hash: 1117859cb3
- status: draft
- report: unsigned-cmp-codegen-ignores-u-suffix.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10; completed 2026-12-15
- kind: fact

**Says.** Collects path predicates (vreg, constant, kind) from adjacent CMP/TEST_ZERO–JUMPIF instruction pairs and from return-value tracing in `has_taken` functions, writing them into `c->pr_vreg`, `c->pr_k`, `c->pr_kind` for the lifetime path walk.

**Needs.**
1. The function is called only from the lifetime driver with a fully populated `LtCtx` for a yasc unit with `-Wlifetime` active, so that `c->nvars`, `c->n`, `c->inl`, `c->ret_status`, `c->has_taken`, and `ir->lt_vars` are set.
2. A JUMPIF at index `i` is preceded by its flag-producing CMP/TEST_ZERO at `i-1` on every CFG path that reaches the JUMPIF; hidden entries (computed goto, `asm goto`, switch table, `setjmp` re-entry) must not enter at or after the JUMPIF.
3. A `kind == 1` status-sign predicate (line 6198) is collected only for a vreg semantically connected to the function's status contract, not for any unrelated signed local tested against zero.
4. A `kind == 2` loop-bound predicate (line 6200) is collected only for a loop whose bound variable and body are connected to the out parameter whose existence set `loop_preds`; the assignment to the loop index must dominate the test.
5. The return-path `ntest` inflation (lines 6272–6274) must match the candidate constant `cvk[k2]`, not only the vreg, so that returning a variable does not promote an unrelated `v == K` predicate.
6. Unsigned integer operands are either rejected or handled with unsigned semantics; `lt_cond_lt` (lines 5415–5428) normalizes conditions as signed and the operand check (lines 6220–6223) rejects only float and struct types.
7. The 64-candidate cap (line 6231) and 32-predicate cap (line 6291) must report precision loss or mark affected variables untracked, not silently drop predicates.
8. The return-temp trace (lines 6250–6257) must not trace through a `LOAD`/`ASSIGN` belonging to an inlined body when the outer `RETURNVALUE` is not marked inlined.
9. `nconst` acceptance (lines 6287–6289, 6292) must only accept a predicate when the constant assignment dominates the test or loop entry, not merely when the assignment exists somewhere in the function.

**Checked by.**
1. `lifetime.c: lt_find_preds` is called only from `lifetime.c:6974`, inside the lifetime pass initialization which is gated by `tcc_ir_lt_active()` (line 55: requires `tcc_state->yasc` and `warn_lifetime`).
2. NOTHING.
3. NOTHING.
4. NOTHING.
5. NOTHING.
6. NOTHING.
7. NOTHING.
8. NOTHING.
9. NOTHING.

**Tried.** The original `next35` ordinary-C programs missed `lt_find_preds`; the three `o0` verdicts (`r1_2.c`, `r2_2.c`, `r4_2.c`) are an unsigned-comparison codegen miscompile unrelated to `lt_find_preds` (`unsigned-cmp-codegen-ignores-u-suffix.md`). On 2026-12-15, `review_pipeline.py eval` on a valid yasc diagnostic program (`lt_test.yc` with `// diag: -Wlifetime` and `#pragma yasc`) ran **48 of 90 lines** of `lt_find_preds` with verdict `same`.

**Open.** Unreached branches in `lt_test.yc` (L6198–6203, 6209, 6214–6216, 6219, 6224, 6228, 6232, 6244–6269, 6272–6274, 6289, 6294–6297) include `kind == 1` status-sign predicates, `kind == 2` loop-bound predicates, `has_taken` return-temp tracing, and the 64-candidate / 32-predicate caps; conditions 2–9 remain only partially checked.

## `lt_block_scope_check`

- hash: 65ab2e8e93
- status: draft
- report: dangling-block-scope-scalar-not-checked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Warns (-Wdangling-pointer) when a pointer variable that may hold the address of a block-scope array/struct is dereferenced, passed, returned or stored after that block's scope has ended.

**Needs.**
1. Every block-scope local whose address can be taken is a candidate object (name, range, scope start/end).
2. The scope range [start,end) matches the block exactly.
3. A pointer to the object is found through copies, offsets (ADD/SUB), LEA, loads and variable moves.
4. Liveness at the scope end: a pointer variable is dead after leaving the range, and is live again only after a new assignment.
5. Merges at joins: a pointer dead on one path and valid on another is reported only where the use is reached by the dead one.
6. Re-entering the scope (goto/loop back edge) makes the pointer live again only through a new assignment, not the old value.
7. A use of the dead pointer (deref, call arg, return, store) is reported once per variable; a pure comparison is not a use.
8. Resources: more than 32 variables, temps across blocks, allocation freed.

**Checked by.**
1. NOTHING for scalars: symtab.c:1507 registers arrays/structs only (lifetime.c:9093-9099 skips unnamed objects)
2. 9093 (o[4]/e range tests), 9101
3. 9113-9160 (two linear passes), bs_block 8979-8993
4. 9196-9202 and bs_kill via bs_block 8959
5. 9203-9204 (union of in_l/in_d)
6. NOTHING proven (b3, a goto back into the block with a use inside, gives no false warning: same)
7. 8970, 8935, bs_report said[] (said is per variable, per object)
8. 9176 (batches of 32), 9224-9230

**Tried.**
1. a1, a4, a6 (int x in block, p=&x, use after): no warning at -O0/-O1/-O2 -> new bug dangling-block-scope-scalar-not-checked.md.
3. a2 (array elem &a[i+1] in loop), a3 (&s.b copied to q): reported correctly.
5. a5 (struct with one int): reported.
4,5,7. b1 (pointer reassigned to a global before use, loop), b2 (p=&y after block), b4 (compare only): no false warning.
6. b3 (goto back into block, use inside): no false warning; the opposite (stale pointer after re-entry) not tried.

**Open.**  Not judged: callv/borrows path (yasc call results), the >32-variable batch. Weak: line 9192 and 9202 never ran; the join lines 9199-9201, 9203-9204 ran only in the loop and goto programs (a2, b1, b3).

## `bs_block`

- hash: 04f0fde69c
- status: draft
- report: dangling-block-address-through-ternary-temp-not-followed.md, dangling-block-address-stored-in-memory-not-followed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Walks one basic block and updates which followed pointer variables/temps hold the address of the block-scoped object (live) or a pointer to it after its block ended (dead), warning when a dead one is dereferenced, passed, returned or stored.

**Needs.**
1. Every copy of the object's address (LEA, ASSIGN, ADD/SUB offset, LOAD, borrowing call result) propagates live/dead to its destination.
2. A temp's state survives from its definition to every use, also across basic blocks (`?:`).
3. A pointer written to memory (member, element, address-taken variable) and read back keeps its state.
4. Leaving the block by any edge turns live into dead (bs_kill + caller's edge rule).
5. A new value (non-pointer or unrelated) written to the variable clears its bits.
6. Dead dereference, passed argument, return and store are reported once per variable.
7. A variable's bit index is inside the 32-wide window.

**Checked by.**
1. 8979-8993 (ASSIGN/LEA/STORE/LOAD/ADD/SUB/FUNCCALLVAL)
2. NOTHING (tgen == gen only inside one block: 8882, 8949)
3. NOTHING (8975-8976 skips memory stores; loads of memory give 0)
4. 8959-8960 and lifetime.c:9201-9202
5. 9009-9010
6. 8963-8970, 8917-8919
7. 9006

**Tried.**
- a1 (direct copy, `buf+2`, `&buf[3]`, ...): judge `same`, warned as expected.
- a3 f1/f2/f4 (if/else join, `q = q + c`, `q[c]`) and a4 f2/f4 (`arr + 1`, `q++`): warned correctly.
- b1, b4 f1, a3 f3 (`?:` temp across blocks): missed (judge `o0`), dangling-temp-lost-across-blocks.md.
- b2, b3, a2 f1, a2 f2, a4 f3 (struct member, array element, global `g`, `&q` pointer): missed (judge `o0`),
  dangling-store-to-memory-not-followed.md. a2 line 14 ("stored in global 'g'") is another check's correct warning
  that the program does not expect.
- a4 f1 `strchr(buf, 1)`: not warned; newlib's strchr has no borrows declaration, and the check follows a call result
  only when the callee says it borrows (lifetime.c:8828-8830): not a defect.
- a2 f3 loop with a return inside: warned on line 21 as expected.

**Open.**  Back edge into the block is documented as not followed (not tried). More than 32 followed variables (base windows) not tried. The judge compared -O1, -O2, -Os with -O0 for every program: no level differs from -O0.

## `dp_block`

- hash: ad3950478c
- status: draft
- report: dp-compare-clears-on-any-frame-address.md, dp-store-through-param-not-cleared.md, dp-store-through-indexed-global-or-copy-missed.md, dangling-block-address-through-ternary-temp-not-followed.md, dp-load-of-followed-global-not-followed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  One block's transfer for the dangling-frame-address dataflow: updates which followed variables/globals hold a frame address, warns at a return/store through a parameter, and at function exit for globals.

**Needs.**
1. A temp's value is used only in the block that defined it (gen).
2. A variable/global holds a frame address after a store/assign exactly if the stored value was one, and loses it when overwritten.
3. ADD/SUB of an address keeps it; a pointer difference (SUB of two addresses) is not an address.
4. `p == &v` (else branch) clears p only if p can hold nothing but v's address.
5. A store of a frame address through a parameter (or a copy) outliving the call is reported, unless overwritten before return.
6. A store through any non-local memory (global array element, copy of param) is reported.
7. Every exit of the function (including via computed goto/switch) reports globals still holding a frame address; a callee clearing the global is considered.
8. Loads of a followed global propagate its value; ternary joins keep the address.

**Checked by.**
1. 8458 (tgen == gen) keeps a temp only in its defining block, which a ?: temp (defined in two blocks) violates: dp-ternary-address-temp-lost-at-join.md
2. 8642-8645, 8581-8588
3. 8621-8622 for ADD/SUB; NOTHING for the difference of two addresses (b2/b3 ran with no false warning though: the sub is not reported)
4. NOTHING (8661-8664 only checks kinds)
5. 8556-8571 reports at the store; overwrite NOTHING
6. NOTHING
7. 8680-8694 for plain returns; IJUMP/SWITCH_TABLE returns silently at 8683; callee clearing NOTHING
8. NOTHING: a SYMREF load gets 0 in dp_value (dp-load-of-followed-global-not-followed.md); a ?: join: dp-ternary-address-temp-lost-at-join.md

**Tried.**
- 4: out/b1.c, out/a1.c: `p == &z` / `p == &y` clears p although p is (or may be) &x: missed warning, o0 (dp-compare-clears-on-any-frame-address.md)
- 5: out/a3.c: `*pp = &x; *pp = 0;` false warning, o0 (dp-store-through-param-not-cleared.md)
- 6: out/a4.c (`garr[c] = &x`, gcc silent too), out/a5.c (`int **q = pp; *q = &x`, gcc warns): missed, o0 (dp-store-through-indexed-global-or-copy-missed.md)
- 3: out/a2.c, out/b2.c, out/b3.c: pointer difference to int/long: no false warning (same)
- 7: out/a7.c: callee `use()` clears g, still warned (o0 against the program's expectation; not a defect: the check does not look into callees, gcc's silence comes from interprocedural knowledge; the suite's global_cleared requires the clear in f itself)
- 7: out/a9.c: `goto *t` after `g = &x`: tcc warns at line 7, as gcc does; the o0 comes from the program, which expects nothing (verifier)
- out/a10.c: `if (c) pp = buf; *pp = &x;`: tcc warns "stored through 'pp'"; correct on the c == 0 path where pp is the parameter; the o0 comes from the program's missing expectation (verifier)
- 8: out/a6.c `p = g` then `g = 0; return p`: missed, o0 (dp-load-of-followed-global-not-followed.md); out/a8.c `p = c ? &x : &y; return p`: missed, o0 (dp-ternary-address-temp-lost-at-join.md; the if/else form warns)

**Open.**  The FUNCPARAMVAL/borrow lines 8597-8605 (yasc `borrows`) were not run, nor the `c->base` > 0 chunks (more than 32 followed items), nor the float/yasc paths.

## `lt_exit`

- hash: 3b246a1a31
- status: draft
- report: lifetime-nested-drop-member-not-checked.md, lifetime-out-param-copy-silences-not-written.md, lifetime-drop-param-alias-or-null-path-false-not-freed.md, lifetime-param-member-by-variable-index-freed-not-reported.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  At a return or the function end it reports what a tracked variable still owns (leak), an `out`/`?out` parameter
not written, a view/`drop` struct parameter's owned member left freed/moved or not dropped, and a global's owned member left
moved/freed.

**Needs.**
1. Every tracked variable that still owns memory at the exit is reported once, with the right line.
2. An out parameter's target is written on every path to this exit (also when written through a copy of the pointer).
3. A `drop` parameter's every owned member, nested ones too, is released or null at the exit; a null/maybe-null parameter drops nothing.
4. A non-drop view parameter's owned member is not left freed/moved (unless null); moved members through read-only params say so.
5. Members reached through an alias of the parameter (`p = b`) count as the parameter's.
6. A global's owned member left freed/moved is reported, not after a call that may rewrite it.
7. An untracked variable (address escapes) is skipped only where the check said it stopped following it.

**Checked by.**
1. 5278 lt_leak (b1,d1 leaks and early-return lines matched).
2. 5286-5288 for variables the pre-pass tracks; NOTHING for a pointer copied into a local (6564 untracked, 5276).
3. 5329-5331 for direct members; NOTHING for nested members (5296 `b >= c->nvars`) and for the null path of `*?b`.
4. 5311, 5321 (matched: freed/moved/read-only/partial paths, null-after-move at `if (!n) return`).
5. NOTHING (drop: false error; inout/`b + i`: silent).
6. 5340-5348 (matched g1..g5: moved/freed on one path, loops, member of a global struct).
7. NOTHING for params (5276 silent skip; the "does not follow" warning is for owned variables only).

**Tried.**
- 2: conditional/loop/switch/goto writes in out params (c2, c3, c4): reported; copies `q = x`, `x + 0`, `q++` silent -> out-param-copy-silences-not-written.md.
- 3: nested struct member under drop (d4/e1) silent -> nested-drop-member-not-checked.md; `*?b` and alias -> drop-param-alias-false-not-freed.md.
- 5: `b + i`, `bs[i]` (index paths skipped at 5296 pidx) are silent for inout and read-only params (e1 r4/r5) -> lifetime-param-member-by-variable-index-freed-not-reported.md (verifier).
- 6: global path states after a call to a user-file prototype: the call forgets the global (by design, test file says so).

- Verifier (o0 verdicts): every o0 program's extra or different lines were read. Not bugs: the per-exit-path wording
  (`if (c) *x = 1;` gives "is not written" for the path that jumps to the end; c3 p3, c4 q3/q5/q6/q7, c2 o8, b1 d3/d6,
  d2 k6), exits named at the `return` line not the brace (c1), the program's own errors (b2 35/41 maybe-null to `use`,
  c1 11 / d1 13-14 leak on assignment, c2 38 write through a read-only `y`, d2 43 use after move), warnings the
  expectations left out (unused/inout/const). Partial `out struct` member writes (c4 q1/q2) silent: design.
  b1 d4 -> nested report; e1 r2/r3/r7/r8, f1 -> drop-param-alias report; c2 o4/o7, c3, c4 q4 -> out-param report.
  a1/a2 rejected (`#include "..."`).

**Open.**  The judge forbids `#include "..."` and has no yasc libc on its path, so globals could only be tested without
calls (move/return); a global kept across a libc `free` was checked only by hand with tcc. `LT_IO_EXIT`/`io` bits (lines
5279-5284, -Wparam-access) not tried. Partial writes of `out struct` members (`p->a` only) are not reported at all: taken as
design, not judged. Programs used: 15 of 40.

## `tcc_ir_lt_add_var`

- hash: 3adb9e188f
- status: draft
- report: lifetime-selfp-cap-32-silent.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Registers one local or parameter with the lifetime check: its name for messages, struct/array objects, int names for index messages, and for a pointer or handle a tracked IRLtVar (kind bits, out/inout flags, exclusive-param fact, view-struct-param member records, restrict local).

**Needs.**
1. Every variable the check must follow gets a record; a cap that refuses one is said, not silent.
2. lt_grow leaves capacity for the slot just written (power-of-two growth on the counts passed).
3. Struct/array locals take the early return and never also become IRLtVar; non-pointers never become one.
4. LTV_OWNED/MAYBE/OUT/TAKEN/HANDLE/MUT bits follow the declared qualifiers (plain C pointer: view maybe, unchecked: view only).
5. Variables from an inline expansion and error-recovered plain pointers are silent.
6. `inout` is set only for a non-const, non-owned, non-out view parameter in a yasc unit; 2 for a struct target.
7. A checked struct-view parameter is registered in lt_selfp with the right drop/ro bits and, for drop, one record per owned member.
8. A restrict local is registered for its borrow check.
9. Exclusive-parameter facts (yf_excl) only for owned or restrict-view params, at most 8.

**Checked by.**
1. NOTHING for lt_selfp (line 197 cap 32 refuses silently); fnames/inames caps 256 (lines 102, 126) only lose names
2. lines 74-76 (lt_grow), call sites 104, 115, 128, 136, 201, 211, 224: capacity doubles at powers of two, covers each write
3. line 119 (return), line 134
4. lines 147-166
5. lines 141, 154
6. lines 169-176
7. line 193-219 (but see 1: NOTHING past 32 params)
8. line 222
9. line 183-188 (cap 8 silently drops a fact; optimisation only)

**Tried.**
- NOTHING (1): out/x33.c (judge o0: the expected error is missing) against out/x32.c (same); out/e33.c, out/d2.c: 33rd and later drop/const struct view params give no diagnostic; e32.c does.
- Judge o0 on a1-a4, b1, b2, c4, c8, c9, c12, d1, d2, e8, e32, e33 (verification 2026-12-11): the programs' own defects, not the compiler: no prototype for the checked function (a 'no previous prototype' warning on every one), no expect comments (b*, c*, d*, e*), and in a1-a4 the expect comments miss the programs' other diagnostics (a const view parameter, `0` as a null pointer, a maybe-null argument, an uninitialised array) or name a warning where tcc reports an error, or the declaration line where tcc reports at the closing brace. The diagnostics themselves are right except d2/e33 (lifetime-selfp-cap-32-silent.md).
- out/a1.c-a4.c: drop struct param with unreleased member, read-only view freeing a member, use after free, array-of-struct owned members: all reported correctly.
- out/b1.c, b2.c, c*.c: error output is capped at 8 messages, not a registration problem.

**Open.**  Not run: -fyasc-facts exclusive params (cap 8), restrict locals, inout flag variants, in_inline_expansion silence, the 256 name caps, out/outarg bits. The code hardly ran beyond the struct-view parameter path.

## `tcc_ir_restrict_check`

- hash: b4ee2857ab
- status: draft
- report: restrict-view-defined-by-add-not-checked.md, restrict-member-borrow-whole-object-false-error.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  For each `restrict view` local r with one known source (a variable or a frame object), warns on every instruction that reaches that source directly while r is still live, once per source line.

**Needs.**
1. r's source is found from every definition of r and all agree; otherwise r is skipped.
2. A definition that only offsets r (`r = r + k`, `r++`) keeps the source.
3. The source is found through the temps and copies in the block, however long the expression.
4. Liveness of r is exact over the CFG (loops, goto, switch).
5. An access reaches the object only if it touches the borrowed part of it.
6. Only direct accesses are reported; instructions of the borrow chain and inlined bodies are not.
7. The warning is not lost by the one-per-line rule.

**Checked by.**
1. 10897-10904 (k == -1 or differing keys skip r)
2. NOTHING (ADD/SUB give k = -1: r is skipped)
3. 10897-10899 only for an ASSIGN/LEA/LOAD definition; an ADD definition (`r = buf + x`, any non-constant index) gives k = -1 and r is skipped (restrict-self-offset-not-followed.md). rs_source (10796) follows temps up to 6 steps, each found by ix_def within IX_REACH = 16 instructions (2040).
4. 10928-10953 (dataflow and backward walk)
5. NOTHING (10843: whole frame object)
6. 10954 (chain[i], rs_in_inline)
7. 10954, 10959 (last_line set only on a warning)

**Tried.**
2: out/c1.c, out/b3.c: `r = r + 1`, `r = r + i`, `r++`, `r += 1`: no diagnostic (restrict-self-offset-not-followed.md).
3: out/b2.c f: `r = buf + <long index>`: no diagnostic; the cause is not the index length but the ADD definition (`r = buf + x` is missed too), same report. `1 + buf`, `buf + 4 - 3` fold to a constant address and are reported (b2.c g, h).
4: out/c4.c goto back edge; out/b4.c g switch: reported correctly.
5: out/b4.c f: sibling member: false error (restrict-borrow-whole-object-false-positive.md).
6: out/c2.c f: write through an inlined callee given buf: reported at the call.
c2.c g: line 16 (`r2 = buf + 2` reads buf while r is live) and the second line-18 message (for r2) are correct; the program expected only one.
b1.c: `r = p` with p an `inout` view is refused by design ("a view may be shared", static_analysis_todo.md S3); lines 7-8 follow from p being r's source variable. Not a defect.
c3.c: does not parse (`owned(free)` after a declarator); invalid program.
Every program also gets "'f' defined but not used" (unused static functions), which the judge counts against the expectations; it is not a defect.
The a1-a4 programs cited by the first version of this card are not in out/.

**Open.**  Not tried: reassigned owned source (c3.c did not parse), a loop with the write before and after r's use, two definitions of r from different offsets, r borrowed from a pointer param's loaded member, the depth limit 6 in rs_source, a ternary source (documented as not checked), a copy of r kept after r's last use (documented as not followed). 12 programs; -O1 and up were run by the judge but the lines were only compared with the diagnostics.

## `lt_dangling_check`

- hash: 08febc38f2
- status: draft
- report: dp-var-copy-not-followed.md, dp-ternary-merge-into-var-not-followed.md, dp-frame-address-in-local-memory-not-followed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Warns when a local's address is returned through a pointer variable, or stored through a parameter or into a global that outlives the frame.

**Needs.**
1. Every VAR that can hold a frame address is in c.vars (pre-pass).
2. A copy, cast or offset of a followed VAR is itself followed.
3. A temp's frame state survives into the blocks that read it (`?:` joins).
4. A frame address stored in memory (local struct member, array element) is followed when loaded back.
5. A store of a non-frame value clears the item; a compare clears only the compared address.
6. The dataflow reaches a fixpoint over the loop/back edges and every 32-item chunk.
7. A global is reported once, only if it still holds the address at a real function exit (not main, not noreturn).

**Checked by.**
1. lifetime.c:8756 only for dest of an instruction with `frame`.
2. NOTHING (8726 follows TEMP sources only): dp-var-copy-not-followed.md
3. NOTHING (dp_value 8458 tgen==gen): dp-ternary-merge-into-var-not-followed.md
4. NOTHING (dp_loc 8511 follows SYMREF globals only; a LOAD through a vreg lvalue gets no state, 8614): dp-frame-address-in-local-memory-not-followed.md (`s.p = &x; return s.p;`, out/a3.c f4; a3.c f5 `a[k&1]` is silent in gcc too).
5. 8642-8645 for vars; compare clear: NOTHING (8659-8673 clear p on a compare with any frame address, not only the one p holds: open docs/bugs/dp-compare-clears-on-any-frame-address.md).
6. 8783-8802 fixpoint loop; chunk loop 8777.
7. 8680-8695, 8764.

**Tried.**
- if/else assignment of two addresses, loop assignment, p=p in loop: reported (c2.c, a4.c f7).
- 60 pointer variables, chunk 2 (d2.c): reported.
- `p += k&1`, `x + (k&1)`, `&x[k&3]`: reported (b1.c g3-g5).
- store of a copy to a global after the copy: missed (d1.c s1, same cause as 2); direct `g = p`: reported at line 13 (d1.c s2; its expect comment sits on line 14, the program's slip, gcc warns at 13 too).
- casts/offsets of a followed VAR (a2.c f2, b1.c g1/g2, c1.c h1-h3): missed, cause 2. `?:` (a4.c f6, e1.c w2): missed, cause 3.
- `q = p; *q = 5; return p;`: reported (e1.c w1).
- `(unsigned long)p | 0` round trip: reported (e1.c w3).

**Open.**  Inlined callees at -O1+ (call result borrow) and the yasc `borrows` annotations were not attacked; ASSIGN of struct values holding pointers not tried. 12 of 40 programs used. The root causes of the three reports were read from the code and the -O0 IR, not confirmed by a patch. (Verified 2026-12-11 by claude-opus-5-5: verdicts in fsec/r1.verdicts.)

## `tcc_ir_view_escape_check`

- hash: 95e1f3c68e
- status: draft
- report: view-escape-loaded-pointer-followed-into-temp-only.md, view-escape-store-through-global-or-loaded-pointer-not-reported.md, view-escape-pointer-difference-false-error.md, view-escape-returned-owned-handle-false-error.md, view-escape-move-on-one-path-hides-stored-view.md, view-escape-limits-silent.md, view-escape-address-taken-copy-not-followed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: reports

**Says.**  Reports a view parameter, or a view of an owned variable, that is returned or stored where it outlives the function, and misused `borrows(member)` members.

**Needs.**
1. Every view parameter and owned variable is a source, or the check says it is not followed.
2. Every `borrows(member)` entry the function touches is tracked.
3. Every variable that may receive a source is followed.
4. A pointer read through a source is followed wherever it goes (temp, variable, call argument).
5. A value that is not a pointer into the source carries no bits.
6. Every destination that outlives the function counts as one.
7. A move excuses a stored view only on the paths that move.
8. An owned or view result is recognised for every owning type (pointer, handle).
9. Facts join over every way into a block (computed goto, asm goto, switch, setjmp).

**Checked by.**
1. NOTHING (caps at 10458, 10482; report limits-silent)
2. NOTHING (10504; report limits-silent)
3. NOTHING (round cap 10562, report limits-silent; address-taken 10631, report address-taken-copy)
4. NOTHING (10614, 10597; report loaded-pointer). Stored directly or returned directly works (10301; ran).
5. NOTHING for SUB of two pointers (report pointer-difference).
6. NOTHING for global-derived and loaded destinations (10251-10256; report store-through-global-or-loaded-pointer). Direct global and direct parameter are handled in `ve_block`.
7. NOTHING (10727; report move-on-one-path)
8. NOTHING (10507; report returned-owned-handle)
9. NOTHING here (relies on `cfg.c: tcc_ir_cfg_build` successors; not read, not attacked).

**Tried.**
- 1-3: 31 owned variables, 28 parameters, 17 member entries, a chain of 10 copies in a loop (`out/r/owncap.c`, `parcap.c`, `entcap.c`, `rounds.c`; `out/c.c`, `e.c`, `i.c`, `n.c`): silent (o0); one less (`c2.c`, `owncap_ctl.c`, `i2.c`, `entcap_ctl.c`): reported. A copy whose address is taken (`out/v/addr2.c`): silent.
- 4: `out/v/load.c` (`h2.c`-`h4.c`): silent into a variable or a borrowing call. 6: `out/v/dest.c` (`g.c`, `k.c`): silent.
- 5: `out/a.c`, `out/v/diff2.c`: false error. 7: `out/b.c`: silent; `out/v/moved2.c`: reported. 8: `out/d.c`: false error.
- 9: nothing.
- Return of a loaded pointer (`return s->name`, `return *pp`): reported correctly.
- `g = id(k ? p : q)`, `g = s->name + n`: reported correctly.
- `out[1] = p`, `out[i] = p`, `t->v[i & 3] = p` through a parameter: reported correctly.
- Owned pointer stored in a global and returned: silent, correct.
- A view parameter whose own address is taken (`r = &p; g = p`): reported correctly.

**Open.**  Lines that ran in no program: the overflow warning (10718-10720) and the `?`/parameter kinds of the owned
report (10728-10737, a view of an owned variable stored through a parameter). `ve_block` and the other helpers were read only where the probes led; the borrows(member) dead/alias logic
(10092-10185) was not attacked. Line 10512 (`c.allowed`) takes only pointer results, so a view handle result is
unchecked: no program, as `int borrows(a) f(...)` does not parse. Condition 9 not attacked. A temp set twice with
`multi` and the `ovar`/origin join (10578-10592, `borrows(member)` from locals) did not run.

## `un_check`

- hash: 2fc0e82c5f
- status: draft
- report: ua-decl-not-reapplied-on-loop-back-edge.md, yasc-undefined-address-to-inlined-in-param-not-reported.md, switch-value-diagnostic-reported-after-switch-body.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: fact

**Says.**  Forward "may be uninitialised / may be set" dataflow over the raw IR, 32 variables at a time, that emits the
uninitialised-read and (yasc) address-without-value diagnostics, then frees the `un_*` records.

**Needs.**
1. Every variable is uninitialised from its declaration on every path into its scope.
2. A re-entry of the scope forgets the previous value; a loop that does not re-enter it keeps it.
3. Every read of a followed variable reaches `un_read`.
4. Every write of it (incl. asm outputs) sets it on the edges where it happens, and only there.
5. The CFG has every edge (switch, computed goto, asm goto).
6. Join is union of both bits, iterated to a fixpoint.
7. A C variable whose address is taken (or captured) is not followed.
8. yasc: `&v` that reaches something which may read it needs a value, inlined callee or not.
9. yasc: `&v` to `out` sets it, to `?out` may set it, inlined or not.
10. A temp holding `&v` is trusted only with one definition.
11. Chunks of 32 are independent and cover all variables.
12. A report names the line of the source read.

**Checked by.**
1. 7925 (entry), 7944 (edges, forward only: broken for switch cases and backward goto, second way in ua-decl-not-reapplied-on-loop-back-edge), 7736.
2. 7944; loop back edge: NOTHING (`ua-decl-not-reapplied-on-loop-back-edge`).
3. 7739-7743.
4. 7744-7750; asm goto label edges: NOTHING here (known `asm-goto-output-not-stored-on-jump-edge`).
5. 7900: `cfg.c: tcc_ir_cfg_build`.
6. 7930-7949.
7. 7801, 7824-7826.
8. 7647, 7666 for real calls; inlined `in` / `inout` with `= undefined`: NOTHING (report).
9. 7693, 7685: `lifetime.c: un_note_outparams`.
10. 7859-7860.
11. 7912, 7940-7951, `un_bit` / `un_var_bit`.
12. NOTHING: it trusts `q->line_num`, wrong for the switch value (report).

**Tried.**
- 1: declaration first in a switch case or after a backward goto's label (`out/s1.c`, `s2.c`, `d2.c`, `t1.c`, `t4.c`; aggregate twin `s3.c`): never applied (o0); a statement before it: reported.
- 8: inlined `in` / `inout` (`out/i1.c`, `i3.c`): hit; a real call (`i4.c`): same.
- 12: switch value (`out/sl.c`, `m.c`): line after the switch body (o0).
- 2: do-while with the declaration at the loop head (`out/d1.c`, `d3.c`): definite read demoted to "maybe".
- 4: asm `=r`, `+r`, `=m` (`out/t2.c`): as expected; the asm-goto label path warns falsely (known report's cause).
- 3, 5: compound ops, `++`, long long, double, pointer, function pointer, index, `?:`, `&&` (`out/m.c`): only the
  switch line differed. Computed goto, dense switch (`out/t3.c`): same.
- 9: inlined `out` / `?out`, ternary of two addresses (`out/i2.c`): same.
- 11: 70 variables, reads in the second and third chunk (`out/c40.c`): same; no `&v` / `out` in that program.

**Open.**  `&v` temps across chunks (7647-7663) with more than 32 yasc variables; `*t = value` partial stores through a
cast address (7652-7663 counts them as a full set); asm goto edges in yasc; `tcc_ir_cfg_build` itself not read.

## `dp_loc`

- hash: 6e64e504eb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Looks up (and when `add` is non-zero, inserts) the global `SYMREF` destination `dest` by `(sym, addend)` in `c->locs`, returning its item index `c->nv + i`, or `-1` if `dest` is not a `SYMREF` lvalue or is absent with `add == 0`.

**Needs.**
1. `c` and `c->ir` are non-null, and if `c->nlocs > 0`, `c->locs` holds `c->nlocs` valid entries.
2. `dest` is a valid `IROperand`; `irop_get_sym_ex` / `irop_get_symref_ex` return non-null `sym` for `IROP_TAG_SYMREF`.
3. Every `c->nv + i` item index fits in `DpCtx` bitmask chunks (`c->base .. c->base + 31`) when later queried with `add == 0` after `c->nv` is finalized.
4. `sym` identity (`c->locs[i].sym == sym`) corresponds 1-to-1 with the global storage object (no alias symbols).

**Checked by.**
1. `lt_dangling_check` (`lifetime.c:8703-8761`) zero-initializes `c` and sets `c.ir = ir`; `lt_grow` (`L72-77`) allocates/doubles `c->locs` at powers of 2.
2. L8511-8515 checks `irop_is_none(dest)`, `irop_get_tag(dest) != IROP_TAG_SYMREF`, `!dest.is_lval`, and `!(sym = irop_get_sym_ex(c->ir, dest))`, and guards `ref ? ref->addend : 0`.
3. `lt_dangling_check` (`L8740`) calls `dp_loc(&c, dest, 1)` during the prepass before `c.nv` is finalized, and `dp_block` (`L8577`) calls `dp_loc(c, dest, 0)` in chunk loops `for (c.base = 0; ... c.base < nitems; c.base += 32)` (`L8777`).
4. NOTHING (exposed to `alias-symbol`: two `Sym *` for one object produce distinct entries).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 15 of 16 lines of dp_loc ran; not: 8520.

**Open.**  Non-zero `addend` (`g.field = &x`), `add == 0` miss on untracked globals, and `alias-symbol` pairs were not exercised.

## `dp_var_name`

- hash: cabb9d1e31
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the token name string of followed variable `c->vars[v]`, or `"a pointer"` if `dp_name` finds no name record.

**Needs.**
1. `c` and `c->ir` are non-null, and `0 <= v < c->nv`.
2. `get_tok_str(n->tok, NULL)` returns a valid NUL-terminated string.

**Checked by.**
1. `dp_block` (`L8551-8553`) passes `DP_INDEX(v1)` where `v1` has `DP_VIA`, which is only encoded from `v < c->nv` (`dp_value` / `dp_block`).
2. L8531 falls back to `"a pointer"` when `dp_name` (`L8369-8375`) returns `NULL`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Returning a local's address held in a variable (`DP_VIA` at `TCCIR_OP_RETURNVALUE`, triggering `dp_var_name` at `L8553`) was not triggered in the clean probe.

## `bs_in`

- hash: cfdef7fae2
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero iff instruction index `i` lies within the tracked block scope range `[c->start, c->end)`.

**Needs.**
1. `c` is non-null and `[c->start, c->end)` bounds the block-scoped object's instructions.

**Checked by.**
1. Caller `bs_block` (`L8959`) and `lt_block_scope_check` (`L9196`) pass instruction indices from the function's IR and `BsCtx` initialized for one block scope.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of bs_in ran.

**Open.**  Nothing.

## `bs_var`

- hash: 5be5ff3b06
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index in `c->vars[0 .. c->nv - 1]` matching `vreg`, or `-1` if not found.

**Needs.**
1. `c` is non-null, and if `c->nv > 0`, `c->vars` has at least `c->nv` entries.

**Checked by.**
1. Callers `bs_vreg` (`L8887`) and `bs_block` (`L9005`) run after `lt_block_scope_check` populates `c.vars` and `c.nv`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of bs_var ran.

**Open.**  Nothing.

## `bs_vreg`

- hash: b2b7030fe1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the block-scope liveness flag (`BS_LIVE`, `BS_DEAD`, or `0`) currently held by `vreg` and writes the tracked variable index (or `-1`) to `*var`.

**Needs.**
1. `c` and `var` are non-null.
2. For `TCCIR_VREG_TYPE_TEMP`, `pos < c->ntemps` and `c->tgen[pos] == c->gen` before reading `c->tvar[pos]` and `c->tflag[pos]`.
3. For `TCCIR_VREG_TYPE_VAR`, `v = bs_var(c, vreg)` is within the current 32-variable chunk `[c->base, c->base + 32)` so `v - c->base` is in `0..31`.

**Checked by.**
1. Callers (`bs_value` `L8906`, `bs_deref` `L8935`) pass `&var` / `&var1` / `&var2`; L8876 initializes `*var = -1`.
2. L8877-8886 checks `vreg < 0`, `pos >= c->ntemps`, and `c->tgen[pos] != c->gen`.
3. L8887 checks `TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_VAR || (v = bs_var(c, vreg)) < c->base || v >= c->base + 32`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 13 of 14 lines of bs_vreg ran; not: 8878.

**Open.**  Multi-chunk (`c->nv > 32`) `bs_vreg` calls and `BS_DEAD` state reads were not triggered in the clean probe.

## `bs_value`

- hash: c6b283c5b3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `BS_LIVE` if `op` is the stack address (or `first && TCCIR_OP_LEA` address) of the tracked block-scoped local, else delegates to `bs_vreg` if `op` is a vreg value, or returns `0`.

**Needs.**
1. `c`, `q`, and `var` are non-null.
2. `lt_is_addr(op)` or `(first && lt_lea_of_local(q, op))` guarantees `op` is a `STACKOFF` whose `irop_get_stack_offset(op)` is a frame offset comparable to `[c->lo, c->hi)`.
3. Non-address value operands are filtered by `irop_is_vreg_value(op)` before calling `bs_vreg`.

**Checked by.**
1. L8896 initializes `*var = -1`; `bs_block` (`L8961-8962`) passes valid `q` and `&var1`/`&var2`.
2. L8899 checks `lt_is_addr(op) || (first && lt_lea_of_local(q, op))`, both of which (`L1954-1964`) require `IROP_TAG_STACKOFF && irop_is_local && !irop_is_llocal`.
3. L8904-8906 checks `!irop_is_vreg_value(op)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 10 of 10 lines of bs_value ran.

**Open.**  `TCCIR_OP_LEA` (`lt_lea_of_local`) branch was not specifically verified in IR.

## `bs_report`

- hash: c1cee5a5d2
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wdangling-pointer` warning once per followed variable `var` (or anonymously when `var < 0` or unnamed) when `c->report` is non-zero.

**Needs.**
1. `c` and `c->ir` are non-null, and `c->oname` is a valid token id.
2. If `var >= 0`, `var < c->nv` and `c->said` has at least `c->nv` bytes.

**Checked by.**
1. L8912 returns immediately when `!c->report`; `lt_block_scope_check` initializes `c.oname` and `c.said` (`tcc_mallocz(c.nv)`).
2. `var` comes from `bs_vreg` (`*var = v` in `[c->base, c->base + 32)` where `v < c->nv`, or `tvar[pos] - 1` copied from `var1`/`var2`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Warning emission (`tcc_warning_c(warn_dangling_pointer)` at L8922 and L8927) was not triggered by the clean probe.

## `bs_deref`

- hash: 6f18fe2959
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reports a block-scope dangling-pointer warning via `bs_report` when lvalue vreg operand `op` dereferences a `BS_DEAD` pointer.

**Needs.**
1. `c` is non-null and `op` is a valid `IROperand`.
2. Only `op.is_lval && irop_get_tag(op) == IROP_TAG_VREG` operands are checked via `bs_vreg`.

**Checked by.**
1. `bs_block` (`L8963-8965`) passes valid `c` and operands `src1`, `src2`, `dest`.
2. L8934-8935 checks `!irop_is_none(op) && op.is_lval && irop_get_tag(op) == IROP_TAG_VREG` and `bs_vreg(...) == BS_DEAD`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 5 lines of bs_deref ran; not: 8935-8936.

**Open.**  The `bs_vreg(...) == BS_DEAD` true branch (dangling dereference after block end) was not triggered in the clean probe.

## `bs_kill`

- hash: e1490f80b6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Transitions all currently `BS_LIVE` variables in `c->live` into `c->dead` and clears `c->live` when leaving a block scope mid-block.

**Needs.**
1. `c` is non-null.
2. Any `TEMP` holding `BS_LIVE` defined inside `[c->start, c->end)` cannot be read outside `[c->start, c->end)` in the same basic block, because `bs_kill` only moves `c->live` to `c->dead` and does not kill `c->tflag`.

**Checked by.**
1. `bs_block` (`L8959-8960`) calls `bs_kill` with valid `c` when `i > bb->start_idx && bs_in(c, i - 1) && !bs_in(c, i)`.
2. NOTHING (standard C compound blocks cannot yield a value/temp across `}`, though GNU statement expressions `({ ... })` would if their `end` were tracked at the inner `}`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of bs_kill ran.

**Open.**  Interaction with any temporary surviving past `c->end` in the same block is unguarded in `bs_kill`.

## `lt_selfwd_check`

- hash: 8808be0189
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Scans IR instructions linearly and warns under `-Wlifetime` if the result of a `selfwd` call (one whose return type is owned or borrowed depending on a choosing parameter) is stored, tested, or used for anything other than `TEMP`-to-`TEMP` `ASSIGN` or direct `RETURNVALUE`.

**Needs.**
1. `ir` and `calls` are non-null; `nt = ir->next_temporary_variable >= 0`.
2. When `q->op == TCCIR_OP_ASSIGN` overwrites a `dtemp` with a non-forwarded source, `fwd[dpos]` must be cleared (or not falsely propagated).
3. `q->op == TCCIR_OP_FUNCCALLVAL` must not skip checking `ops[0]` if `ops[0]` is a forwarded temp (e.g. indirect call target).
4. Control-flow merges (`?:`) must not let one forwarded arm pass when another arm is non-forwarded (covered by `sel-return-forwarded-checks-one-ternary-arm.md` in `lt_sel_forwarded`).

**Checked by.**
1. L9025-9029 checks `!any || !n` and allocates `fwd` of size `nt + 1`; L9038 and L9044 check `< nt`.
2. NOTHING (`L9073` explicitly skips `q->op != TCCIR_OP_ASSIGN`, leaving stale `fwd[dpos]` if `ASSIGN` assigns a non-forwarded source to `dtemp`).
3. NOTHING (`L9043` unconditionally skips `q->op == TCCIR_OP_FUNCCALLVAL` for both `s = 0` and `s = 1`, unlike `FUNCCALLVOID`).
4. `lt_sel_forwarded` / `lt_selfwd_check` linear scan (see `sel-return-forwarded-checks-one-ternary-arm.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 29 of 38 lines of lt_selfwd_check ran; not: 9048-9051, 9054-9059, 9067-9069.

**Open.**  Warning branches (`L9055`, `L9067`) and `ASSIGN`-to-`TEMP` propagation (`L9048-9051`) were not triggered by the clean probe.

## `ve_item`

- hash: 2b3664a278
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the slot index (`0..63`) in `c` for `(base, start, e, idx)`, creating one if absent and setting `c->overflow = 1` (returning `-1`) if all 64 slots are full.

**Needs.**
1. `c` is non-null and `0 <= c->nitems <= 64`.
2. Callers check for `< 0` return when `c->overflow` occurs so `-1` is never shifted into a `uint64_t` bitmask.

**Checked by.**
1. L9339-9343 bounds `c->nitems` at `64`, setting `c->overflow = 1` and returning `-1`.
2. `ve_kill_item` (`L9390`) checks `if (it < 0 ...)` and `ve_kill_sources` (`L9427, L9429`) checks `it >= 0`; `ve_block` (`L10107, L10142`) checks `it >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 9 lines of ve_item ran; not: 9341-9342.

**Open.**  The `c->nitems == 64` overflow path was not exercised.

## `ve_item_alias`

- hash: 2f8524af82
- status: draft
- report: lifetime-ve-item-alias-misses-inner-index-across-bases.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero if tracked `borrows(member)` items `i` and `j` (of the same field-borrows entry `c->ient`) may refer to the same member instance through aliasing bases or variable/unknown indices.

**Needs.**
1. `c` is non-null and `0 <= i, j < c->nitems`.
2. When `c->ibase[i] != c->ibase[j]` and `ve_base_alias(c, c->ibase[i], c->ibase[j], 0)` is true (e.g., `h->in[i]->arr[k].buf` vs `h->in[0]->arr[0].v`), inner element indices/offsets must still be checked for aliasing even when `c->iidx[i] != c->iidx[j]` or `c->istart[i] != c->istart[j]`.
3. When `c->ibase[i] == c->ibase[j]`, distinct struct arrays at different `istart` must not false-alias, or at least same-array aliasing must be preserved.

**Checked by.**
1. Callers (`ve_kill_sources` `L9429-9430`, `ve_block` `L10108-10109`) pass valid indices `0 <= i, j < c->nitems`.
2. NOTHING (`L9358-9359` requires `c->istart[i] == c->istart[j] && c->iidx[i] == c->iidx[j]`, missing aliasing between `h->in[i]->arr[k].buf` and `h->in[0]->arr[0].v`; verified with `./libs/tinycc/armv8m-tcc -Wlifetime` on `test_ve4.yc`).
3. L9360-9361 checks `(c->iidx[i] != -1 || c->iidx[j] != -1)` and excludes same non-negative index variable with differing `istart` (`arr[k]` vs `arr[k + 1]`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 7 lines of ve_item_alias ran.

**Open.**  See findings report: `ve_item_alias` misses aliasing when `c->ibase[i] != c->ibase[j]` (`ve_base_alias != 0`) and the items differ in inner index (`k` vs `-1` or `k` vs `m`) or constant offset (`arr[k]` vs `arr[1]`).

## `ve_fload`

- hash: 361bac8dea
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Searches `ir->lt_floads` for `vreg` and returns its `YascFieldBorrows` entry index, or `-1` if `vreg` is not a recorded `borrows(member)` load address.

**Needs.**
1. `ir` is non-null, and `ir->lt_floads` holds `2 * ir->lt_nb_floads` entries.

**Checked by.**
1. `ve_block` (`L10099-10100`) passes `c->ir` and `mv >= 0` (`IROP_TAG_VREG`); `lt_floads` is populated during frontend lowering.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of ve_fload ran.

**Open.**  Nothing.

## `ve_kill_item`

- hash: fed0625fa6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks `borrows(member)` item `it` as dead (with `VE_SURE` if `sure`, and recording alias `cause` in `VE_ALIAS`/`icause` if `cause >= 0` and not already dead), unless `it < 0` or `it` is detached (`VE_DET`).

**Needs.**
1. `c` is non-null; if `it >= 0`, `it < 64` (so `1ull << it` is defined) and `c->ikline`/`c->icause` are in bounds.
2. `VE_DEAD`, `VE_SURE`, `VE_DET`, `VE_ALIAS` point into `c->cur[c->nv + 2 * c->nov + 0..4]` within `c->nw`.

**Checked by.**
1. L9390 checks `it < 0` and `VE_DET`; `ve_item` caps `nitems` at `64`.
2. `tcc_ir_view_escape_check` (`L10653, L10656`) sets `c.nw = c.nv + 2 * c.nov + 5` and allocates `c.cur` of `c.nw + 1` `uint64_t`s.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 12 of 12 lines of ve_kill_item ran.

**Open.**  Alias-cause killing (`cause >= 0`) on an item that is detached (`VE_DET`) was not exercised.

## `ve_kill_sources`

- hash: be7c9e48b7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  For every `YascFieldBorrows` entry in `c->fent` with a matching source member at `(base, off)` (or `(base, ic, ix)`), kills the borrowing member item at `(base, off - src_off)` and all items that `ve_item_alias` says may alias it.

**Needs.**
1. `c` is non-null, `c->nfent <= 16`, and `yasc_field_borrows(c->fent[f])` returns valid entries or `NULL`.
2. When `off == VE_OFF_ANY` and `ix < 0`, an unknown-index item (`-2`) is created only when `sure` is true (to avoid killing every member on unrelated unannotated variable-index stores).
3. `ve_item_alias` returns 1 for every already-tracked item that may alias `it`.

**Checked by.**
1. L9408 returns early for `base == -1 || base == VE_BASE_LENIENT`; L9414 checks `e && k < e->nsrc`; `tcc_ir_view_escape_check` (`L10504`) caps `c.nfent < 16`.
2. L9422-9425 creates `(base, VE_OFF_ANY, fent, -2)` only `else if (sure)` and `continue`s otherwise.
3. NOTHING (relies on `ve_item_alias`, which has the `ibase[i] != ibase[j]` bug noted above).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 15 of 21 lines of ve_kill_sources ran; not: 9409, 9419, 9422-9425, 9428.

**Open.**  `off == VE_OFF_ANY && ix < 0 && sure` (marking `VE_LOST` for `-2` index) was not exercised.

## `ve_addr_ix`

- hash: 988c882f0d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Retrieves the variable-index vreg `*ix` (or `-1` if none) and constant offset `*ic` recorded for block-local temp `vr`.

**Needs.**
1. `c`, `ix`, and `ic` are non-null.
2. `pos < c->ntemps` and `c->tgen[pos] == c->gen` before reading `c->tix[pos]` and `c->tco[pos]`.

**Checked by.**
1. Callers (`ve_block` `L10358, L10386`) pass valid pointers.
2. L9439-9442 checks `vr >= 0`, `TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP`, `pos < c->ntemps`, and `c->tgen[pos] == c->gen`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of ve_addr_ix ran.

**Open.**  Nothing.

## `ve_path`

- hash: efeb322fbd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Interns a loaded-pointer path `(base, off, idx)` into `c->pb/po/pix/ptk`, returning `VE_PATH0 - k`, or sets `c->overflow = 1` and returns `-1` if `VE_NPATH` paths are already used.

**Needs.**
1. `c` is non-null and `0 <= c->np <= VE_NPATH`.
2. Callers handle `-1` on overflow without constructing out-of-range `VE_PATH0 - k` or treating `-1` as a valid path.

**Checked by.**
1. L9454-9458 checks `c->np == VE_NPATH`, sets `c->overflow = 1`, and returns `-1`.
2. `ve_loaded_path` (`L9528-9529`) checks `id == -1 ? t : id`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 9 lines of ve_path ran; not: 9456-9457.

**Open.**  The `c->np == VE_NPATH` overflow path was not exercised.

## `ve_base_alias`

- hash: 5b863ff24e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `2` if bases `a` and `b` are identical, `1` if both are `VE_PATH` chains whose base pointers may alias at the same or potentially equal indices, or `0` if provably distinct (or `depth > 32`).

**Needs.**
1. `c` is non-null, `depth >= 0`, and `VE_IS_PATH(a)`/`VE_IS_PATH(b)` imply `0 <= VE_PATH0 - a < c->np` (and `< VE_NPATH`).
2. Recursion terminates on acyclic paths (bounded by `depth > 32`).

**Checked by.**
1. L9469 checks `!VE_IS_PATH(a) || !VE_IS_PATH(b) || depth > 32`; `VE_IS_PATH` (`L9446`) bounds `VE_PATH0 - b` to `[0, VE_NPATH)`.
2. L9469 bounds `depth > 32`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 11 lines of ve_base_alias ran; not: 9468, 9471-9476.

**Open.**  Multi-hop `VE_PATH` chains (`depth >= 1`) with `ve_base_alias == 1` vs `0` (different constant offsets at same index) were not exhaustively covered.

## `ve_path_uses`

- hash: 30b77beee0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Walks a `VE_PATH` chain starting at `base` (up to `VE_NPATH` hops) and returns `1` if any path step uses index variable `v`, else `0`.

**Needs.**
1. `c` is non-null and `VE_IS_PATH(base)` guarantees `0 <= VE_PATH0 - base < VE_NPATH`.
2. Bounded iteration in case of malformed path cycles.

**Checked by.**
1. `VE_IS_PATH(base)` (`L9446`) ensures `0 <= VE_PATH0 - base < VE_NPATH`.
2. L9482 bounds `d < VE_NPATH`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 6 lines of ve_path_uses ran; not: 9485.

**Open.**  Nothing.

## `ve_member_tok`

- hash: 18154a351c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Looks up `vr` in `ir->lt_members` and returns its member name token (`ntok` if non-zero, else `tok`), or `0` if not found.

**Needs.**
1. `ir` is non-null, and `ir->lt_members` has `ir->lt_nb_members` entries.

**Checked by.**
1. `ve_loaded_path` (`L9528`) passes `c->ir`; L9494 checks `vr >= 0 && k < ir->lt_nb_members`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of ve_member_tok ran; not: 9496.

**Open.**  Nothing.

## `ve_loaded`

- hash: 986d9da3ed
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` iff `t` is a current-block `TEMP` vreg holding a loaded pointer (`c->tab[pos] == -1 && c->tla[pos] >= 0`), else `0`.

**Needs.**
1. `c` is non-null.
2. `t >= 0`, `TCCIR_VREG_TYPE_TEMP`, `pos < c->ntemps`, and `c->tgen[pos] == c->gen`.

**Checked by.**
1. L9505-9507 checks all four conditions before indexing `c->tgen`, `c->tab`, and `c->tla`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of ve_loaded ran.

**Open.**  Nothing.

## `ve_loaded_path`

- hash: 34c2917e7c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves the address temp `c->tla[pos]` that temp `t` was loaded from and returns its interned `VE_PATH` id (or `t` if the base is unknown/lenient or the path table overflowed).

**Needs.**
1. `c` and `c->ir` are non-null, and `t` satisfies `ve_loaded(c, t)` (so `pos < c->ntemps` and `c->tla[pos] >= 0`).
2. Mutual recursion with `ve_resolve_addr` is bounded via `depth + 1`.

**Checked by.**
1. Callers (`ve_resolve_addr` `L9548` guarded by `ve_loaded(c, b)`, and `L9570` guarded by `L9539-9540` and `c->tla[pos] >= 0`).
2. `ve_resolve_addr` (`L9539`) terminates when `depth > 8`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 10 of 12 lines of ve_loaded_path ran; not: 9520, 9526.

**Open.**  `b == -1 || b == VE_BASE_LENIENT` fallback (`L9519`) and `idx = -2` unknown-index path (`L9526`) were not triggered.

## `ve_resolve_addr`

- hash: 7148e65546
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Decomposes operand vreg `vr` into `(*base, *off)` (or `*off = VE_OFF_ANY` with index `*ix` and constant `*ic`), resolving loaded base pointers into `VE_PATH` ids and folding pointer-load arithmetic.

**Needs.**
1. `c`, `base`, `off`, `ix`, and `ic` are non-null.
2. `vr` is validated for `TEMP`, `pos < c->ntemps`, `c->tgen[pos] == c->gen`, and `depth <= 8` before indexing temp arrays or recursing.

**Checked by.**
1. L9538 initializes all four outputs; callers (`ve_loaded_path`, `ve_block`) pass addresses of stack locals.
2. L9539-9541 checks `vr < 0 || depth > 8 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || pos >= c->ntemps || c->tgen[pos] != c->gen`; `ve_loaded(c, b)` (`L9546`) validates `b` before indexing `bp`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 17 of 27 lines of ve_resolve_addr ran; not: 9541, 9554, 9558, 9561-9562, 9567, 9570-9574.

**Open.**  Cases with `c->tfx[bp] >= 0` (arithmetic folded into a loaded pointer, `L9553-9558`, `L9574`) were not specifically verified in IR.

## `ve_root`

- hash: b5f2f5f8dc
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Follows `VE_PATH` parent links `c->pb` up to `VE_NPATH` steps and returns the root variable, parameter, or base vreg.

**Needs.**
1. `c` is non-null; `VE_IS_PATH(base)` guarantees `0 <= VE_PATH0 - base < VE_NPATH`.
2. Bounded loop in case of unexpected cycle.

**Checked by.**
1. `VE_IS_PATH(base)` (`L9446`) ensures valid index into `c->pb[VE_NPATH]`.
2. L9582 bounds `d < VE_NPATH`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of ve_root ran.

**Open.**  Nothing.

## `ve_under`

- hash: faf15cd939
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` iff `base` is equal to `VE_PATH` `p` or reaches `p` along its `c->pb` chain within `VE_NPATH` hops.

**Needs.**
1. `c` is non-null; `VE_IS_PATH(base)` implies `0 <= VE_PATH0 - base < VE_NPATH`.
2. Bounded iteration (`d < VE_NPATH`).

**Checked by.**
1. L9590 checks `VE_IS_PATH(base)`.
2. L9590 bounds `d < VE_NPATH`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  The `L10128` (`z->in = w` overwrite of a path pointer) call site was not exercised.

## `ve_index`

- hash: 69db55a17e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Extracts linear index representation `(var + *a) * *sc` into `(*v, *a, *sc)` when `op` is a `VAR`/`PARAM` value or a current-block `TEMP` carrying an affine index expression, returning `1` on success or `0` otherwise.

**Needs.**
1. `c`, `v`, `a`, and `sc` are non-null.
2. `op` is a vreg value (`!irop_is_none(op) && irop_is_vreg_value(op)` and `r >= 0`).
3. For `TEMP`, `pos < c->ntemps`, `c->tgen[pos] == c->gen`, and `c->txv[pos] >= 0` before reading `txv/txa/txs`.

**Checked by.**
1. Callers (`ve_block` `L10334, L10368, L10397-10405`) pass stack variable addresses.
2. L9602-9605 checks `irop_is_none(op) || !irop_is_vreg_value(op)` and `r < 0`.
3. L9612-9616 checks `TCCIR_VREG_TYPE_TEMP`, `pos < c->ntemps`, `c->tgen[pos] == c->gen`, and `c->txv[pos] >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 13 of 13 lines of ve_index ran.

**Open.**  Nothing.

## `ve_origin`

- hash: fe19d9a988
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Packs `(base, off)` into a 64-bit origin tag, returning `VE_ORIGIN_UNKNOWN` if `base == -1` or the packed value collides with `VE_ORIGIN_NONE` or `VE_ORIGIN_UNKNOWN`.

**Needs.**
1. `base` is never `1` when `off == 0`, because `(1ull << 32)` is `VE_ORIGIN_NOTHING` (`L9623`).

**Checked by.**
1. `TCCIR_ENCODE_VREG` encodes `VAR`/`PARAM`/`TEMP` vregs with type `>= 1` at bit 29 (`>= 0x20000000`), and `VE_FRAME_BASE`/`VE_PATH0`/`VE_BASE_LENIENT` are negative (`<= -2`), so `base` is never `1`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 3 lines of ve_origin ran.

**Open.**  Nothing.

## `ve_origin_join`

- hash: bcbd6f042a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Joins two 64-bit origin facts `a` and `b` across CFG edges: `VE_ORIGIN_NONE` acts as identity, equal origins keep their value, and differing origins yield `VE_ORIGIN_UNKNOWN`.

**Needs.**
1. Unreached/uninitialized origin slots are initialized to `VE_ORIGIN_NONE` (`0ull`).

**Checked by.**
1. `tcc_ir_view_escape_check` (`L10654, L10663`) zero-initializes `in` with `tcc_mallocz` / `memset(..., 0, ...)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of ve_origin_join ran.

**Open.**  Nothing.

## `ve_ovar`

- hash: 22b6ee1a7a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index in `c->ovar[0 .. c->nov - 1]` matching `vreg`, or `-1` if `vreg` is not tracked as a local origin variable.

**Needs.**
1. `c` is non-null and `0 <= c->nov <= 16`.

**Checked by.**
1. `tcc_ir_view_escape_check` (`L10590`) inserts at most `c.nov < 16` entries into `c.ovar[16]`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of ve_ovar ran.

**Open.**  Nothing.

## `ve_addr`

- hash: 1ade16e73a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Extracts `(base, off)` from vreg `vr` using the current block's `c->tab`/`c->tao` when `vr` is a valid temp with `c->tab[pos] != -1`, otherwise returning `(vr, 0)`.

**Needs.**
1. `c`, `base`, and `off` are non-null.
2. `vr >= 0` (if `vr < 0`, `TCCIR_DECODE_VREG_POSITION(vr)` is masked, and `TCCIR_DECODE_VREG_TYPE(vr)` is negative so it does not equal `TCCIR_VREG_TYPE_TEMP`).
3. `pos < c->ntemps` and `c->tgen[pos] == c->gen` before reading `c->tab[pos]` and `c->tao[pos]`.

**Checked by.**
1. Callers (`ve_field_ok`, `ve_block` `L10167, L10195, L10325, L10357, L10385`) pass stack variable addresses.
2. Callers ensure `vr >= 0` (or `TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP` when `vr < 0`, since `vr >> 29 < 0`).
3. L9649 checks `TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && c->tgen[pos] == c->gen && c->tab[pos] != -1`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 9 lines of ve_addr ran.

**Open.**  Nothing.

## `lt_handle`

- hash: 62b3ab3e78
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero iff tracked variable or member path `v` is in `[0, c->nvars + c->npaths)` and holds an int handle (`LTV_HANDLE`).

**Needs.**
1. `c` and `c->ir` are non-null, and `c->ir->lt_vars` has at least `c->nvars + c->npaths` allocated entries.

**Checked by.**
1. L2978 checks `v >= 0 && v < c->nvars + c->npaths`; `LtCtx` allocates `lt_vars` sized for `nvars + pcap` (`pcap >= npaths`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of lt_handle ran.

**Open.**  Nothing.

## `lt_handle_null`

- hash: ff1f2d40ed
- status: draft
- report: lifetime-handle-member-lt0-and-ternary-missed.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `LT_N_NULL`, `LT_N_SET`, or `LT_N_NULL | LT_N_SET` indicating whether int-handle operand `op` is invalid (`< 0`), valid (`>= 0`), or either.

**Needs.**
1. `c` and `c->ir` are non-null.
2. For a handle member path read in place (`op.is_lval == 1`, where `lt_read_var` returns `-1` and `lt_value_null` resolves `lt_deref_path`), a narrowed `LT_N_NULL` (definitely invalid) state must be preserved as `LT_N_NULL`, not collapsed into `LT_N_SET`.
3. For a non-variable `TEMP` holding integer handle constants (e.g., `c ? -1 : 1` or `c ? -1 : -2`), validity must be determined by `< 0` rather than pointer `== 0` (`lt_value_null`).

**Checked by.**
1. L2985-2988 checks `irop_is_none(op)` and `irop_is_immediate(op) && !op.is_lval`.
2. NOTHING (`L2993` tests `lt_value_null(c, op) == (LT_N_NULL | LT_N_SET) ? LT_N_NULL | LT_N_SET : LT_N_SET`, discarding `LT_N_NULL` for `if (p->fd < 0) use_fd(p->fd);` — verified with `test_handle4.yc`).
3. NOTHING (`L2993` delegates to `lt_value_null`, which checks `== 0` rather than `< 0` — verified with `test_handle3.yc`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 10 lines of lt_handle_null ran; not: 2986-2988, 2992.

**Open.**  See findings report: `lt_handle_null` silently drops `LT_N_NULL` when a handle member read in place (`p->fd`) was narrowed to `< 0`, and treats ternary integer handle constants (`c ? -1 : 1`) as valid.

## `lt_null_arg`

- hash: 000884993b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wlifetime` warning at `line` when argument `k` (0-based) of `callee` (or an indirect call when `callee == 0`) is passed a pointer with null-state `st` to a non-`?` parameter.

**Needs.**
1. `st` is `LT_N_NULL` or `LT_N_NULL | LT_N_SET` (`lt_null_what(st)`), `k >= 0`, and caller checked `c->report`.
2. If `callee != 0`, `get_tok_str(callee, NULL)` returns a valid name.

**Checked by.**
1. Callers (`lt_instr` `L4487-4488` guarded by `c->report` and `st & LT_N_NULL`, and `L5192-5194` guarded by `c->report` and `null_in & LT_N_NULL`).
2. L3000 checks `if (callee)` before calling `get_tok_str(callee, NULL)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Diagnostic emission (`L3001`, `L3004`) was not triggered in the clean probe.

## `lt_report_unnamed`

- hash: afc7f84cda
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wlifetime` warning for dereferencing an unnamed pointer value (`st`) at `line`, suppressing repeats in an inlined body (`c->cur_inl`) and deduplicating up to the last 8 lines in `c->unnamed_lines`.

**Needs.**
1. `c` is non-null, `c->unnamed_lines` has capacity `8`, and `st` is `LT_N_NULL` or `LT_N_NULL | LT_N_SET`.

**Checked by.**
1. L3010 returns when `!c->report || c->cur_inl`; L3012-3015 bounds loop `k < 8 && k < c->nunnamed` and stores modulo `8`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Warning emission (`L3016`) was not triggered in the clean probe.

## `lt_deref`

- hash: 82eddb75a0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks whether tracked `?` variable or member path `v` may be null on dereference at `line`, emitting a diagnostic (via `lt_report_unnamed` if `LTV_RESULT`, else directly if not silent) and marking `v` non-null (`LT_N_SET`) afterward.

**Needs.**
1. `c` and `c->ir` are non-null, and `0 <= v < c->nvars + c->npaths` (`c->cur[v]` and `lt_vars[v]` in bounds).

**Checked by.**
1. Callers (`lt_instr` `L4194-4199`) pass `v` from `lt_deref_var(c, op) >= 0`, which bounds `v` via `lt_map` (`0 <= v < c->nvars + c->npaths`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 9 lines of lt_deref ran; not: 3025, 3028-3031, 3034.

**Open.**  Diagnostic paths (`st & LT_N_NULL` at `L3023`) were not triggered by the clean probe.

## `lt_deref_value`

- hash: 4289392b72
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks an unnamed temp pointer operand `op` dereferenced as an lvalue (such as a call result or `?:` merge, or an offset `c->tderiv[pos]` from one), reports via `lt_report_unnamed` if it may be null, and clears its null bit to `LT_N_SET`.

**Needs.**
1. `c` is non-null, and if `c->tglob && c->tglob[pos] >= 0`, `c->gslot + g` is within `c->cur`.
2. Temp `op` is a valid `IROP_TAG_VREG` lvalue of `TCCIR_VREG_TYPE_TEMP` within `c->nalias` and current generation (`c->gen`).

**Checked by.**
1. L3044-3045 checks `lt_temp_valid(c, vreg)`; L3054 checks `lt_tpos_valid(c, pos)`; L3062-3066 updates `c->cur[c->gslot + g]` when `g >= 0` else `c->tnull[pos]`.
2. L3044-3049 skips non-lval/non-vreg/invalid temps and values aliased to a variable (`c->palias[pos] >= 0 || c->alias[pos] >= 0`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 11 of 19 lines of lt_deref_value ran; not: 3053-3055, 3060-3066.

**Open.**  Diagnostic emission (`st & LT_N_NULL` at `L3058`) and `c->tderiv[pos] >= 0` offset chains were not triggered with null results in the clean probe.

## `lt_out_read`

- hash: 229cfb3b4c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Records a read-before-write flag (`LT_IO_RBW`) for `inout` parameters or warns under `-Wlifetime` when an `out` parameter's target `*p` is read while still in `LT_W_NO`, then marks it `LT_W_YES`.

**Needs.**
1. `c` and `c->ir` are non-null, and `0 <= v < c->nvars` (or `c->cur[v]` in bounds when `lt_out` / `lt_inout` is checked).
2. If `c->io` is used, `v < c->nvars`.

**Checked by.**
1. `lt_inout` (`L1871-1874`) checks `v >= 0 && v < c->nvars`; `lt_instr` (`L4194-4197`) passes `v` from `lt_deref_var`, and `lt_out` checks `lt_vars[v].kind & LTV_OUT` (only set on `v < c->nvars`); `lt_inout_pass` (`L3149`) is called under `lt_inout(c, pv)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 11 of 13 lines of lt_out_read ran; not: 3082-3084.

**Open.**  The read-before-write warning (`L3083-3085`) was not triggered in the clean probe.

## `lt_out_write`

- hash: 2111c770e6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks `out` or `inout` parameter `v` as written (`LT_W_YES`) in `c->cur[v]`, and sets `LT_IO_WRITTEN` in `c->io[v]` for `inout` parameters when reporting.

**Needs.**
1. `c` and `c->ir` are non-null, and `v < c->nvars + c->npaths` (when `v >= 0`).

**Checked by.**
1. `lt_inout` (`L1873`) checks `v >= 0 && v < c->nvars`; L3098 checks `v >= 0 && lt_out(c, v)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of lt_out_write ran.

**Open.**  Nothing.

## `lt_outmaybe_arg`

- hash: f5f3ff2eda
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` iff `q` is a `TCCIR_OP_FUNCPARAMVAL` passing an argument to a known callee's `?out` parameter (`call->outmaybe`), else `0`.

**Needs.**
1. `c` and `c->ir` are non-null, `q` is a valid `IRQuadCompact`, and `src2` holds an encoded `(call_id, param_idx)` when `q->op == TCCIR_OP_FUNCPARAMVAL`.
2. Adjusted parameter index `k - call->implicit` is in `[0, 32)` before shifting `call->outmaybe >> k`.

**Checked by.**
1. L3108 checks `q->op != TCCIR_OP_FUNCPARAMVAL`; L3112 bounds `call_id >= 0 && call_id < c->ir->lt_nb_calls`.
2. L3113 checks `(k -= call->implicit) >= 0 && k < 32 && k < call->nparams`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of lt_outmaybe_arg ran.

**Open.**  Nothing.

## `lt_outmaybe_bind`

- hash: 7dfec01f86
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` iff `q` (`ASSIGN` or `STORE`) binds `dest` to an inlined callee's `?out` parameter (`out_maybe && arg_index >= 0`), else `0`.

**Needs.**
1. `c`, `c->ir`, and `q` are non-null.
2. `dest` defines a valid `TCCIR_VREG_TYPE_VAR` mapped to `0 <= d < c->nvars`.

**Checked by.**
1. L3122-3124 checks `q->op`, `!irop_is_none(dest)`, `irop_dest_defines_vreg(dest)`, `dv >= 0`, `TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR`, and `(d = lt_map(c, dv)) >= 0 && d < c->nvars`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of lt_outmaybe_bind ran.

**Open.**  Nothing.

## `lt_inout_pass`

- hash: b5b7e2322b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  When an `inout` parameter's pointer `v` is passed to a call, stored, or returned, marks it read (`lt_out_read`) and/or written (`lt_out_write`) depending on whether the callee parameter is `out`/`?out` (`rd = 0`) or `in` (`keep`, `wr = 0`).

**Needs.**
1. `c` and `q` are non-null, and `0 <= v < c->nvars` satisfies `lt_inout(c, v)`.
2. For `FUNCPARAMVAL`, `call_id` and `k - call->implicit` are bounds-checked before indexing `lt_calls` and shifting 32-bit bitmasks `call->out`, `call->outmaybe`, `call->keep`.

**Checked by.**
1. Caller `lt_instr` (`L4325`) checks `lt_inout(c, pv)`.
2. L3139-3140 checks `call_id >= 0 && call_id < c->ir->lt_nb_calls` and `(k -= call->implicit) >= 0 && k < 32 && k < call->nparams`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Passing an `inout` parameter directly to another call's `out` or `in` parameter (`L3135-3147`) was not explicitly exercised in `probe.yc`.

## `lt_note_move`

- hash: 9ae709daeb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a diagnostic note showing the source line and action (`"moved"`, `"freed"`, or `"released"`) where tracked variable/path `v` was previously consumed.

**Needs.**
1. `c` and `c->ir` are non-null, and `0 <= v < c->nvars + c->npaths` so `c->move_line[v]`, `c->move_drop[v]`, `lt_name(c, v)`, and `lt_freed(c, v)` are in bounds.

**Checked by.**
1. Callers (`lt_brow_use` `L3194`, `lt_members_handed` `L2860`, `lt_instr` `L4383`) pass owned variable indices from `brow_own` (`< nvars`) or valid `ov`/`v`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Note emission (`L3156`) was not triggered in the clean probe.

## `lt_brow_set_st`

- hash: 9e8e918b9b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Updates borrower row `r`'s per-owner state slots in `c->cur + c->bbase + c->brow_at[r]` to `ost` for owner `o` (or copies from source borrower row `sr` when `sr >= 0`), setting all other owners in row `r` to `LT_UNINIT`.

**Needs.**
1. `c` is non-null, `0 <= r` is a valid borrower row index, and if `sr >= 0`, `sr` is a valid borrower row index.
2. `c->brow_at[r] + c->brow_n[r]` and `c->brow_at[sr] + c->brow_n[sr]` fit inside `c->cur + c->bbase`, and `c->brow_n[r] <= LT_MAX_BOWN`.

**Checked by.**
1. Callers (`lt_brow_set` `L3177`, `lt_so_set` `L3633`, `lt_instr` `L5244`) check `c->vbrow[v] >= 0` / `c->sbrow[k] >= 0` / `c->gbrow[g] >= 0` before calling.
2. `LtCtx` sizes `brow_at`, `brow_n`, `brow_own` (`LT_MAX_BOWN` columns per row), and `cur` for all borrower rows.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 10 of 10 lines of lt_brow_set_st ran.

**Open.**  Nothing.

## `lt_brow_set`

- hash: 89bc0b44da
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Calls `lt_brow_set_st(c, r, o, LT_OWN, sr)` to set borrower row `r` to own-borrowing from `o` or copying row `sr`.

**Needs.**
1. All preconditions of `lt_brow_set_st` with `ost = LT_OWN`.

**Checked by.**
1. L3177 delegates directly; callers (`lt_out_borrows` `L3516`, `lt_instr` `L4978, L5244`) guard row indices `>= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 3 lines of lt_brow_set ran.

**Open.**  Nothing.

## `lt_brow_use`

- hash: a133e674f3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks borrower row `r` on a read of `name`; if any owner it may borrow from has `LT_MOVED` set, emits a `-Wlifetime` warning (with `lt_note_move`) when `!silent && c->report`, and resets all entries in row `r` to `LT_UNINIT`.

**Needs.**
1. `c` is non-null, `name` is a valid string, and `r` is a valid borrower row index.
2. Every `o = c->brow_own[r * LT_MAX_BOWN + j]` is a valid tracked owned variable index in `[0, c->nvars)`.
3. Diagnostic wording assumes `o` is memory (`"freed"` vs `"moved"` at `L3193`, unlike `lt_note_move` which uses `lt_freed(c, o)` -> `"released"` for int handles).

**Checked by.**
1. Callers (`lt_use` `L3241`, `lt_so_use` `L3639`) guard `c->vbrow[v] >= 0` / `c->sbrow[k] >= 0` and pass `lt_name(c, v)` / `get_tok_str(...)`.
2. `brow_own` is populated from `vbset`/`sbset`/`gbset`, which hold owned variable indices `< c->nvars`.
3. NOTHING (L3193 hardcodes `"freed"` rather than `lt_freed(c, o)`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 14 lines of lt_brow_use ran; not: 3188-3198.

**Open.**  Warning emission (`e[j] & LT_MOVED` at `L3186`) was not triggered in the clean probe.

## `lt_out_borrows`

- hash: 90cbf947f6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Updates view variable `v` written via an `out T *borrows(s) *` call argument to record that it now borrows from owned variable `from` (or resets to `LT_UNINIT` if `from` is invalid/unknown).

**Needs.**
1. `c` and `c->ir` are non-null.
2. `v` is a non-owned, tracked local/param `< c->nvars`, and `from` is validated as a distinct owned variable `< c->nvars` before updating `borrow[v]` / `vbset` / `cur[v]` / `vbrow[v]`.

**Checked by.**
1. Caller `lt_instr` (`L4568-4569`) checks `c->call_tvar[call_id] >= 0`.
2. L3505-3508 checks `v < 0 || v >= c->nvars || lt_owned(c, v) || c->ir->lt_vars[v].untracked` and `from >= 0 && (from == v || from >= c->nvars || !lt_owned(c, from))`; L3515 checks `c->vbrow && c->vbrow[v] >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 10 of 13 lines of lt_out_borrows ran; not: 3506-3508, 3516.

**Open.**  `from < 0` or `c->borrow[v] == -2` (multi-owner `out borrows`) branches were not exercised.

## `lt_so_at`

- hash: c071ae75db
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Finds the tracked borrowing-struct object index `k` whose frame extent `[so[k].off, so[k].off + so[k].size)` contains `off`, setting `*word` to `(off - so[k].off) >> 2`, or returns `-1`.

**Needs.**
1. `c`, `c->ir`, and `word` are non-null, and `c->nsobj <= c->ir->lt_nb_sobjs`.

**Checked by.**
1. `lt_sobj_prepare` (`L3829-3831`) sets `c->nsobj = ir->lt_nb_sobjs` and allocates `c->so_untracked`; callers (`lt_sobj_instr`, `lt_sres_at`, `lt_sobj_prepare`) pass `&w`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 7 lines of lt_so_at ran.

**Open.**  Nothing.

## `lt_so_tpos`

- hash: cb2aee8d38
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the temp position `pos` if `op` is a `TCCIR_VREG_TYPE_TEMP` vreg with `pos < c->nalias`, else `-1`.

**Needs.**
1. `c` is non-null and `c->nalias` equals the allocated size of `so_tfa`, `so_tld`, `so_tcw` (minus 1).

**Checked by.**
1. `lt_sobj_prepare` (`L3757-3773`) allocates `c->nalias + 1` elements; L3551 checks `vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || (pos = TCCIR_DECODE_VREG_POSITION(vr)) >= c->nalias`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of lt_so_tpos ran.

**Open.**  Nothing.

## `lt_so_addr`

- hash: b956a57772
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the frame offset that `op`'s value represents (a direct `&local`, `LEA` of local when `first`, or a temp's recorded `c->so_tfa[pos]`), or `LT_NOADDR`.

**Needs.**
1. `c`, `c->ir`, and `q` are non-null (`q` only dereferenced when `first` is non-zero).

**Checked by.**
1. L3560-3566 checks `irop_is_none(op)`, `lt_is_addr(op) || (first && lt_lea_of_local(q, op))`, `irop_get_vreg(op) < 0`, `!op.is_lval && irop_get_tag(op) == IROP_TAG_VREG`, and `lt_so_tpos(c, op) >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 8 lines of lt_so_addr ran; not: 3561.

**Open.**  Nothing.

## `lt_so_mem`

- hash: 3ca9f29677
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the frame offset accessed by lvalue memory operand `op` (direct `STACKOFF` or dereferenced temp via `c->so_tfa[pos]`), or `LT_NOADDR`.

**Needs.**
1. `c` and `c->ir` are non-null.

**Checked by.**
1. L3573-3579 checks `irop_is_none(op) || !op.is_lval`, `IROP_TAG_STACKOFF && irop_is_local && irop_get_vreg < 0`, and `IROP_TAG_VREG && lt_so_tpos(c, op) >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of lt_so_mem ran.

**Open.**  Nothing.

## `lt_so_word_ptr`

- hash: 0c884c3b0a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero iff 32-bit word `w` (`0 <= w < 64`) of borrowing-struct object `k` holds a pointer according to `lt_sobjs[k].pmask`.

**Needs.**
1. `c` and `c->ir` are non-null and `0 <= k < c->nsobj`.

**Checked by.**
1. L3584 checks `w >= 0 && w < 64` before shifting `pmask >> w`; callers (`lt_sobj_instr` `L3653, L3669`) pass `k = lt_so_at(...) >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of lt_so_word_ptr ran.

**Open.**  Nothing.

## `lt_so_set_list`

- hash: 833e38a06d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Assigns borrowing-struct object `k` the list of `n` owner indices `own` (or marks overflow if `n < 0`), recording them in `c->sbset`/`c->sbcnt` during collection and setting row `c->sbrow[k]` in `c->cur`.

**Needs.**
1. `c` is non-null, `0 <= k < c->nsobj`, and if `n > 0`, `own` has at least `n` entries.
2. When `c->sbrow && c->sbrow[k] >= 0`, `c->brow_at[r] + c->brow_n[r]` fits in `c->cur + c->bbase` and `brow_own` has `LT_MAX_BOWN` entries per row.

**Checked by.**
1. L3591-3596 clamps negative `n` to `0` after setting `c->sbcnt[k] = LT_MAX_BOWN + 1`; callers (`lt_sobj_instr`, `lt_sres_at`) pass valid `k` and `own[4]`.
2. L3600 checks `c->sbrow && c->sbrow[k] >= 0`; `LtCtx` sizes borrower rows and `cur`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 15 of 18 lines of lt_so_set_list ran; not: 3593-3595.

**Open.**  The `n < 0` overflow branch (`L3591-3596`) was not triggered.

## `lt_so_set`

- hash: d7c7ee44ee
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Updates borrowing-struct object `k` to hold owner `o` (in state `ost`) or copy the owners of borrowing-struct object `sk`, recording into `sbset`/`sbcnt` during collection and updating `c->sbrow[k]`.

**Needs.**
1. `c` is non-null and `0 <= k < c->nsobj`; if `sk >= 0`, `0 <= sk < c->nsobj`.

**Checked by.**
1. Callers (`lt_sobj_instr` `L3668, L3685, L3699`) pass `k = lt_so_at(...) >= 0` and `sk = so_tld[sp]`, which `lt_sobj_prepare` (`L3854-3855`) sets from `lt_so_at(...) >= 0`.
2. L3623 and L3632 guard `sk != k`; L3627 bounds `j < n && j < LT_MAX_BOWN`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 13 lines of lt_so_set ran; not: 3625-3629.

**Open.**  Nothing.

## `lt_so_use`

- hash: 73cf6260b7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Checks borrowing-struct object `k`'s borrower row via `lt_brow_use` when a pointer word of `k` is read or passed to a `keep` parameter at `line`.

**Needs.**
1. `c` and `c->ir` are non-null, and `0 <= k < c->nsobj`.
2. `get_tok_str(c->ir->lt_sobjs[k].tok, NULL)` is safe even if `tok == 0` (anonymous silent temp struct).

**Checked by.**
1. Callers (`lt_sobj_instr` `L3654, L3697`) pass `k = lt_so_at(...) >= 0`; L3638 checks `c->sbrow && c->sbrow[k] >= 0`.
2. `lt_sobj_prepare` (`L3824`) sets `o->silent = 1` when `o->tok == 0`, so `lt_brow_use` does not format `name` into a diagnostic (`if (!silent && c->report)`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 4 lines of lt_so_use ran.

**Open.**  Nothing.

## `lt_sres_at`

- hash: aed871ed51
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Applies all inlined borrowing-struct call results scheduled at instruction `i` (`c->sres_first[i] .. c->sres_first[i + 1]`) by mapping their argument owner bindings through `c->bind_owner` into `lt_so_set_list`.

**Needs.**
1. `c` and `c->ir` are non-null, `0 <= i <= c->n`, and `c->sres_first` has `c->n + 2` entries.
2. Each `lt_sres` record has `0 <= r[2] <= 4` (since `own` has 4 elements) and `c->bind_owner` is valid for `[0, c->nvars)`.

**Checked by.**
1. `lt_sobj_prepare` (`L3768-3772`) allocates `c->sres_first` of size `c->n + 2`; `lt_instr` (`L4188-4189`) runs for `0 <= i < c->n`.
2. L3739-3740 skips `k < 0`; L3742 checks `r[3 + j] >= 0 && r[3 + j] < c->nvars && c->bind_owner[r[3 + j]] >= 0` (`r[2]` is capped at 4 when `lt_sres` is recorded).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 10 lines of lt_sres_at ran; not: 3740.

**Open.**  Nothing.

## `lt_arg_source`

- hash: cd895aedef
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Identifies the underlying memory source of `restrict`-call argument `op` at instruction `i`, returning `1 + v` (variable or borrowed owner), `-2 - k` (frame object `k`), or `0` when unknown.

**Needs.**
1. `c`, `c->ir`, and `c->cfg` are non-null, and `0 <= i < c->cfg->num_instrs`.
2. Within the block-local def chain (`d < 6`), `ix_def` only walks backward in the same basic block (`[from, at)`).

**Checked by.**
1. L3906 checks `irop_is_none(op)`; L3907 checks `v >= 0 && v < c->nvars`; L3919-3924 bounds `k < ir->frame_obj_count`.
2. L3913 bounds `d < 6`; L3927 checks `vr < 0 || TCCIR_VREG_TYPE_TEMP`; L3929-3934 checks `j < 0` and limits opcodes to `ASSIGN`, `LEA`, `ADD`, `SUB`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 12 of 29 lines of lt_arg_source ran; not: 3909-3911, 3925-3941.

**Open.**  Variable-backed and borrowed-pointer `restrict` arguments (`L3907-3912`) were not exercised in `probe.yc`.

## `lt_source_name`

- hash: 35587a51da
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the human-readable name for a source key from `lt_arg_source` (`key > 0`: variable name via `lt_name`; `key <= -2`: frame object name formatted into `buf`; else `"the same object"`).

**Needs.**
1. `c`, `c->ir`, and `buf` are non-null (`size > 0`), and `key <= -2` satisfies `-2 - key < c->ir->frame_obj_count`.
2. If `key > 0`, `key - 1 < c->nvars + c->npaths`.

**Checked by.**
1. Caller `lt_restrict_call` (`L3976`) passes `ra[2]` from `lt_arg_source` (which returns `1 + v` with `v < c->nvars`, `-2 - k` with `0 <= k < frame_obj_count`, or `0`) and a 64-byte stack buffer `nb`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  `lt_source_name` is only called when `lt_restrict_call` emits a warning, so it was not executed by the clean probe.

## `lt_restrict_call`

- hash: ebea0769ec
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks all recorded arguments in `c->rarg` for `call_id`, warning under `-Wlifetime` whenever a `restrict` parameter shares a non-zero source key with another argument, then compacts `c->rarg` to remove `call_id`'s entries.

**Needs.**
1. `c` and `call` are non-null, and `c->rarg` holds `4 * c->nrarg` entries.
2. Recorded parameter indices `ra[1]` and `rb[1]` are in `[0, 32)` before shifting `call->restricts`.

**Checked by.**
1. `lt_instr` (`L4541-4545`) calls `lt_restrict_call` only when `c->report && c->nrarg && call->restricts`; L3968 skips `ra[2] == 0`.
2. `lt_instr` (`L4533`) ensures `(k -= call->implicit) >= 0 && k < 32` before recording into `c->rarg`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 14 of 21 lines of lt_restrict_call ran; not: 3976-3981, 3988.

**Open.**  The diagnostic emission branch (`L3977`) was not triggered in the clean probe (non-aliasing buffers).

## `lt_in_clear`

- hash: 7e04d712f9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` iff instruction `i` falls inside a recorded automatic-object pre-initializer zero-clear range (`lt_istores` entry with `r[2] < 0`), else `0`.

**Needs.**
1. `c` and `c->ir` are non-null, and `c->ir->lt_istores` has `3 * c->ir->lt_nb_istores` entries.

**Checked by.**
1. L3995 loops `k < c->ir->lt_nb_istores`; `lt_instr` (`L4661`) calls `lt_in_clear` with valid `c` and instruction index `i`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of lt_in_clear ran; not: 3998.

**Open.**  Partial initializer zero-clearing of a struct containing a non-`?` pointer (`lt_istores` with `r[2] < 0`) was not specifically verified in IR.

## `lt_init_store`

- hash: ecda913688
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  For a `TCCIR_OP_STORE` at instruction `i` falling within an initializer-store range (`r[2] >= 0`), checks `lt_value_null(c, src1)` and warns with a fix-it note if a possibly-null pointer initializes a non-`?` struct member (`r[2] > 0`) or array element (`r[2] == 0`).

**Needs.**
1. `c` and `c->ir` are non-null, and `c->ir->lt_istores` has `3 * c->ir->lt_nb_istores` entries.
2. If `r[2] > 0`, `r[2]` is a valid token id for `get_tok_str`.

**Checked by.**
1. `lt_instr` (`L4181-4182`) guards `q->op == TCCIR_OP_STORE && ir->lt_nb_istores && c->report && !c->cur_inl`.
2. `lt_istores` records `r[2]` from the member token (`> 0`) or `0` for array elements.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 15 lines of lt_init_store ran; not: 4011-4015, 4019-4023.

**Open.**  Warning emission (`st & LT_N_NULL` at `L4013` and `L4019`) was not triggered in the clean probe.

## `sc_join`

- hash: 61736f722e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the joined state of all elements and overlapping ranges of class `k` (indices `0..0x7fff`) by calling `sc_join_range(c, st, k, 0, 0x7fff)`.

**Needs.**
1. All array element indices in class `k` lie within `[0, 0x7fff]` and `k >= 0`.

**Checked by.**
1. Caller `sc_refresh` passes `k = c->cls[v] >= 0`; `0x7fff` exceeds `IR_LT_MAX_ELEM` / array slot limits (NOTHING enforces `idx <= 0x7fff` inside `sc_join`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of sc_join ran.

**Open.**  nothing

## `sc_trip_start`

- hash: 5d7c5cf514
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Initializes the loop vitem `st[pr->vit]` at the start of an exact loop's trip from either `st[pr->rng]` (plus other overlapping ranges) when `pr->exact == 2 && st[pr->rng]`, or `sc_join_range(c, st, k, pr->lo, pr->hi)` otherwise.

**Needs.**
1. `c != NULL`, `st != NULL`, `pr != NULL`, with `pr->exact != 0`, `c->nslot <= pr->vit < c->nslot + c->nvit`, and `c->cls[pr->vit] >= 0`.
2. If `pr->exact == 2`, `pr->rng` is a valid state index in `[0, c->ni)`.

**Checked by.**
1. Callers (`sc_index_written` L11758, `sc_loop_edge` L11774) check `pr->exact` before calling `sc_trip_start`.
2. `tcc_ir_slot_check` (`L12771-12794`) assigns `pr->rng` in `[0, c->ni)` for every `exact == 2` pair.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 10 lines of sc_trip_start ran; not: 11696.

**Open.**  nothing

## `sc_flush`

- hash: 184d705158
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Propagates a modified vitem state `s` (when `(s & SC_STBITS) && (s & SC_VIA)`) into every constant slot `x` of `v`'s class `k` whose `SC_STBITS` would change, setting `SC_VIA | SC_VAGUE` and copying `move_drop`.

**Needs.**
1. `c != NULL`, `st != NULL`, `0 <= v < c->ni`, and `c->cls[v] >= 0`.
2. Calling `sc_flush` only when `v` has been modified since refresh (`s & SC_VIA`).

**Checked by.**
1. L11709 guards on `(s & SC_STBITS) && (s & SC_VIA)`; L11712 checks `c->cls[x] == k`.
2. Callers (`sc_const_elem`, `sc_index_written`, `sc_loop_edge`, `sc_leak_point`) pass vitems or `pr->vit` with `c->cls[v] >= 0` (note `sc_leak_point` L11872 calls `sc_flush` unconditionally, relying on L11709 to return if `!(s & SC_VIA)`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 9 lines of sc_flush ran.

**Open.**  nothing

## `sc_refresh`

- hash: f7a7fed197
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resets vitem `v`'s state `st[v]` to `sc_join(c, st, c->cls[v])` and, if `st[v] & SC_MOVED`, copies `move_drop` from the first `SC_MOVED` slot or `exact == 2` range in class `k`.

**Needs.**
1. `c != NULL`, `st != NULL`, `c->nslot <= v < c->nslot + c->nvit`, and `c->cls[v] >= 0`.

**Checked by.**
1. Callers (`sc_const_elem`, `sc_access`, `sc_index_written`, `sc_loop_edge`) only pass vitems from `c->nslot .. c->nslot + c->nvit - 1`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 12 of 12 lines of sc_refresh ran.

**Open.**  Branch L11733–11738 (`move_drop` copied from an `exact == 2` range when no constant slot has `SC_MOVED`) was not exercised by a variable-bound move loop followed by another vitem refresh.

## `sc_index_written`

- hash: 8d2fa3f219
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  When instruction `i` defines vreg `v`, updates every tracked vitem indexed by `v`: if `i` is a summarised loop's step (`pr->step == i`), saves `c->cur[x]` into `c->cur[pr->res]`, refreshes `x`, and restarts the trip (`sc_trip_start`); otherwise flushes and refreshes `x`.

**Needs.**
1. `c != NULL`, `c->nvit > 0`, and `0 <= i < c->n`.
2. Every `pr->step` in `c->pair` corresponds to the single step instruction of a loop whose body modifies `v` nowhere else.

**Checked by.**
1. `sc_block` (`L12105-12106`) calls `sc_index_written` only when `c->nvit && !irop_is_none(dest) && irop_dest_defines_vreg(dest)`.
2. `sc_find_loops` (`L12286-12299`) rejects any loop where `iv` is written at any instruction other than `s`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 14 of 14 lines of sc_index_written ran.

**Open.**  Non-loop write to an index variable (`p == c->npair` at L11756) can be exercised by writing `i = 0` outside a summarised loop; in `probe.yc`, `i` and `j` are read-only parameters in `sc_test_guards_and_vitems`, so L11756 was not hit directly there.

## `sc_loop_edge`

- hash: 159eccae34
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Updates loop-related states on CFG edge `b -> t` (`t == -1` on function exit): initializes `pr->res` and `pr->vit` on entry to loop header `pr->hb`, summarizes `pr->res` into `pr->rng` (`exact == 2`) or constant slots (`exact == 1`) on the normal exit `hb -> exit_b`, or flushes `pr->res | st[v]` on any other exit from the loop.

**Needs.**
1. `c != NULL`, `st != NULL`, `0 <= b < c->cfg->num_blocks`, and `t` is `-1` or `< c->cfg->num_blocks`.
2. For `exact == 1` (`L11805`), `r == 0` (header's zero-trip exit before any iteration) can safely clear `st[x]` to `0` because `pr->lo <= pr->hi` ensures at least one trip executes and joins back in.
3. For `exact == 2`, `b == pr->hb && t == pr->exit_b` only takes effect on `st[pr->rng]` when `r & SC_VIA` (trips that wrote nothing leave `st[pr->rng]` untouched).

**Checked by.**
1. Caller `sc_block` (`L12175-12186`) passes `b`, `bb->succs[s]` or `-1`, and `out + s * c->ni`.
2. `sc_find_loops` (`L12413`) requires `lo <= hi` for `exact == 1` and checks that `hb -> e` is the only exit (`L12364-12377`).
3. L11787 checks `if (r & SC_VIA)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 39 of 41 lines of sc_loop_edge ran; not: 11818-11819.

**Open.**  Early/abnormal loop exits (`t < 0 || !pr->blk[t]` with `!(b == pr->hb && t == pr->exit_b)`, L11816–11820) were not included in `probe.yc`.

## `sc_sel`

- hash: 831fc56711
- status: draft
- report: slot-return-in-block-leak-missed.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if item `x`'s scope ends at instruction `sel` (when `sel >= 0`, `c->end[x] == sel`) or lasts to the end of the function (when `sel < 0`, `c->end[x] < 0 || c->end[x] >= c->n`).

**Needs.**
1. `c != NULL` and `0 <= x < c->ni`.
2. Early exits from inner scopes (`return`, `break`, `goto` out of a block) are also checked, not only `sel < 0` or falling through `c->end[x]`.

**Checked by.**
1. Callers (`sc_leak_point` L11841, L11853, L11868, L11877) iterate over valid indices `0 <= x < c->ni` / `pr->vit`.
2. NOTHING: `return`/`break`/`goto` inside an inner block passes `sel = -1`, skipping inner-block items whose `0 <= c->end[x] < c->n` (`slot-return-in-block-leak-missed.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of sc_sel ran.

**Open.**  See `slot-return-in-block-leak-missed.md` for inner-scope items missed on early `return`/`break`/`goto`.

## `sc_leak_point`

- hash: ce9a42f4c2
- status: draft
- report: slot-return-in-block-leak-missed.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Flushes loop results and checks for leaks among all ranges, vitems, and constant slots whose scope matches `sel` at `line` (`where`), resetting their state when `reset` is non-zero.

**Needs.**
1. `c != NULL`, `where != NULL`, `c->cur` has length `>= c->ni`, and `c->ldone` has length `>= c->nslot`.
2. Every exit from an item's scope invokes `sc_leak_point` with a matching `sel` (not missed on `return`/`break`/`goto` out of a block).
3. For `exact == 2` ranges (`L11855-11861`), `c->cls[pr->vit]` is in `[0, c->nslot)` so `c->ldone[k]` is in bounds.

**Checked by.**
1. `tcc_ir_slot_check` allocates `c.ldone` of size `nslot + 1` and `c.cur` of size `c.ni + 1`.
2. NOTHING for early exits from inner scopes (`slot-return-in-block-leak-missed.md`).
3. `sc_make_vitem` sets `c->cls[pr->vit] = e0` with `0 <= e0 < nslot`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 23 of 31 lines of sc_leak_point ran; not: 11843-11844, 11856-11859, 11863, 11871, 11874.

**Open.**  Warning emission (`L11859`) for a leaked `exact == 2` range was not triggered by the leak-free `probe.yc`; see `slot-return-in-block-leak-missed.md` for early exits from inner blocks.

## `sc_bound_root`

- hash: 7f21d298c2
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Traces a variable loop bound `v` back through up to 4 single-definition `ASSIGN`/`LOAD` copies to return the parameter vreg whose value is invariant across loops, or `0` if `v` is address-taken, multiply defined, or modified.

**Needs.**
1. `ir != NULL`, `0 <= n <= ir->next_instruction_index`, and `v >= 0` is a valid vreg.
2. Copy chains of depth `<= 4` from an unmodified parameter cover the variable bounds that should share a range.

**Checked by.**
1. Caller `sc_find_loops` (`L12402`) passes `ir`, `c->n`, and `bv` from `ix_var >= 0`.
2. L12205 checks `!lt_vreg_addrtaken(ir, v)`; L12214–12224 checks `PARAM` with `nd == 0`, or `VAR` with `nd == 1`, `ASSIGN`/`LOAD`, and non-addr `VAR`/`PARAM` source; depth > 4 conservatively returns `0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 18 of 22 lines of sc_bound_root ran; not: 12217, 12220, 12224-12226.

**Open.**  nothing

## `sc_make_vitem`

- hash: c12bdc9b20
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Finds or allocates (when `ix` has a source name and `c->nvit < SC_MAX_VIT`) the vitem slot for array class `e0` indexed by `ix + dl`, returning its index or `-1`.

**Needs.**
1. `c != NULL`, `0 <= e0 < nslot`, `c->it` has capacity `>= nslot + SC_MAX_VIT`, and `c->it[e0].pre <= c->it[e0].suf <= strlen(c->it[e0].name)`.
2. Callers handle `-1` (when `ix_name` is 0 or `c->nvit == SC_MAX_VIT`) by marking the local untracked (`SC_ESCAPE`).

**Checked by.**
1. Callers (`tcc_ir_slot_check` L12583, L12694) pass `e0` found in `0..nslot-1` and allocate `cap = nslot + SC_MAX_VIT + 2 * SC_MAX_PAIR + 1`; `c->it[e0]` is built by the frontend with valid `pre`/`suf`.
2. `tcc_ir_slot_check` (`L12583-12584`, `L12598`) triggers `SC_ESCAPE` on `< 0` when indexing memory; L12694 leaves `escape = 1` and triggers `SC_ESCAPE` at L12714.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 19 of 19 lines of sc_make_vitem ran.

**Open.**  `SC_MAX_VIT` (16) overflow path was not exercised.

## `sc_escape_said`

- hash: 5de740e926
- status: draft
- report: slot-address-to-variable-unfollowed.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a once-per-local `-Wlifetime` warning that item `x`'s local is reached in a way the check does not follow, extracting the root variable name before `[` or `.`.

**Needs.**
1. `c != NULL`, `0 <= x < c->nslot`, and `c->it[x].name` is NUL-terminated.
2. Callers mark `c->untracked` after calling `sc_escape_said` (L12528–12529) and invoke it for all escape paths, not only variable-index escapes.

**Checked by.**
1. `SC_ESCAPE` macro (`L12524-12530`) iterates `x_ < nslot`.
2. NOTHING for escapes where `say` is 0 (e.g. local's address copied to a variable or stored, see `slot-address-to-variable-unfollowed.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  `sc_escape_said` is not exercised at runtime by `probe.yc` because `probe.yc` avoids unfollowed index expressions (`a[i * 2]`) and escaping element addresses; see `slot-address-to-variable-unfollowed.md`.

## `tcc_ir_note_tagged`

- hash: 0cb00e6293
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends an `IRTagNote` recording a tagged-union member access (`kind`, `vr`, `off`, `sym`, `tu`, `m`, `line`) at `ir->next_instruction_index` to `ir->tag_notes`.

**Needs.**
1. `ir != NULL` and `ir->tag_notes` / `ir->nb_tag_notes` are initialized (zero/NULL initially).

**Checked by.**
1. Caller (`unary.c:817-823`) passes `tcc_state->ir`; `lt_grow` handles initial NULL / power-of-two reallocations.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 7 lines of tcc_ir_note_tagged ran.

**Open.**  Global tagged-union access (`kind == 2`, `sym != NULL`) was not included in `probe.yc`.

## `tg_def`

- hash: fa4f2f6e25
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the instruction index defining temporary vreg `vr` in `[max(from, at - IX_REACH), at)`, or falls back to its unique function-wide definition `tg_tdef[pos]` if it has one (`-1` otherwise).

**Needs.**
1. `ir != NULL`, `vr >= 0` is a `TCCIR_VREG_TYPE_TEMP`, and `tg_tdef` / `tg_ntdef` have been initialized by `tcc_ir_tag_check`.
2. If `tg_tdef[pos] >= 0`, that unique definition dominates the use at `at`.

**Checked by.**
1. Caller `tg_vreg_addr` (`L12959-12964`) checks `TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP` before calling `tg_def`, and `tcc_ir_tag_check` (`L13412-13438`) initializes `tg_tdef`/`tg_ntdef`.
2. `tg_tdef[p]` is only non-negative when `vr` has a single definition in the entire function (`L13434`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of tg_def ran.

**Open.**  Cross-block `tg_tdef` fallback (when `ix_def` returns `-1`) was not specifically isolated, though `switch (w->k)` may exercise it depending on IR layout.

## `tg_same_base`

- hash: 60fa333329
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if two `TgKey` descriptors `a` and `b` have the same `kind`, `id`, and `sym`, else 0.

**Needs.**
1. `a != NULL` and `b != NULL`.
2. Distinct symbols represent distinct objects (no symbol aliasing).

**Checked by.**
1. Callers (`tg_find`, `tg_forget_base`, `tg_item_at`, `tg_instr`) pass valid `TgKey *` pointers.
2. NOTHING for aliased global symbols (exposed to `alias-symbol` bug class).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of tg_same_base ran.

**Open.**  Aliased global symbols (`alias-symbol`) were not tested.

## `tg_mem`

- hash: 2797f9b236
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves a memory lvalue operand `op` at instruction `i` into its `TgKey` `*k` by stripping `is_lval` and calling `tg_vreg_addr` from the enclosing block start.

**Needs.**
1. `ir != NULL`, `cfg != NULL`, `k != NULL`, and `0 <= i < ir->next_instruction_index`.

**Checked by.**
1. L13002 returns 0 if `irop_is_none(op) || !op.is_lval`; callers (`tg_value_key`, `tg_value_item`, `tg_instr`, `tcc_ir_tag_check`) pass valid instruction indices `i` in `[0, n)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of tg_mem ran.

**Open.**  nothing

## `tg_addr`

- hash: c419ce53f3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves a non-lvalue address operand `op` at instruction `i` into its `TgKey` `*k` via `tg_vreg_addr` from the enclosing block start.

**Needs.**
1. `ir != NULL`, `cfg != NULL`, `k != NULL`, and `0 <= i < ir->next_instruction_index`.

**Checked by.**
1. L13012 returns 0 if `irop_is_none(op) || op.is_lval`; caller `tg_instr` (`L13295`) passes valid `i` from block walk.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 4 lines of tg_addr ran; not: 13013.

**Open.**  nothing

## `tg_released`

- hash: 64da56b5d0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks owned item `it` (`key * YASC_TAG_MAXOWN + item + 1`) of a tagged union as no longer owning (`TG_OWN` cleared) and released (`TG_REL` set) in state `st`.

**Needs.**
1. `t != NULL`, `st != NULL`, `it >= 1`, `(it - 1) / YASC_TAG_MAXOWN < t->nkeys`, and `(it - 1) % YASC_TAG_MAXOWN < 32`.

**Checked by.**
1. Callers (`tg_instr` L13292–13294, L13311–13313) guard on `it != 0` from `tg_value_item`, which only returns `x * YASC_TAG_MAXOWN + item + 1` with `0 <= x < t->nkeys` and `0 <= item < y->nown <= YASC_TAG_MAXOWN`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of tg_released ran.

**Open.**  nothing

## `tg_find`

- hash: 6db47d36be
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the tag key index in `t->keys[0 .. t->nkeys - 1]` matching `k` (`tg_same_base` and `off == k->off`), or `-1` if not found.

**Needs.**
1. `t` and `k` are non-null, and `t->keys` has at least `t->nkeys` entries.

**Checked by.**
1. `tcc_ir_tag_check` allocates `t.keys` of size `nn >= t.nkeys`; callers (`tg_value_key`, `tg_instr`, `tcc_ir_tag_check`) pass valid `k`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of tg_find ran.

**Open.**  Nothing.

## `tg_bit`

- hash: c075de6632
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the single bit `1u << i` for named tag value `v` in `yasc_tagged[tu]`, or `YASC_TAG_OTHER` if `v` is not one of the union's named `when(...)` values.

**Needs.**
1. `0 <= tu < yasc_ntagged`, and `yasc_tagged[tu].nvals <= YASC_TAG_MAXVALS` (`< 32`).

**Checked by.**
1. `yasc_tagged_when` (`struct.c:773`) caps `nvals < YASC_TAG_MAXVALS`; `tg_where` (`L13131`) and `tg_instr` (`L13349`) pass `no->tu` / `t->ktu[j]`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 6 lines of tg_bit ran; not: 13067.

**Open.**  Nothing.

## `tg_negate`

- hash: 76943033e5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the logical complement of comparison token `cond` (`TOK_EQ`/`TOK_NE`, signed/unsigned `<`/`<=`/`>`/`>=`), or `0` for unrecognized codes.

**Needs.**
1. None beyond valid token code `cond`.

**Checked by.**
1. `tg_where` (`L13113`) handles `cond == 0` by returning `~0u` (unknown/all values).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 13 lines of tg_negate ran; not: 13076-13085.

**Open.**  Nothing.

## `tg_holds`

- hash: e725a4e277
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Evaluates `x COND c` as 32-bit unsigned (for `EQ`, `NE`, `ULT`, `UGE`, `ULE`, `UGT`) or 32-bit signed (for `LT`, `GE`, `LE`, `GT`), returning `1` for unrecognized `cond`.

**Needs.**
1. Tag values fit in 32-bit `int32_t`/`uint32_t` (matching `yasc_tagged_resolve` which restricts tags to integer/enum members).

**Checked by.**
1. `yasc_tagged_resolve` (`struct.c:848`) enforces integer/enum tag members; L13105 conservatively returns `1` on unknown `cond`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 15 lines of tg_holds ran; not: 13096-13105.

**Open.**  Nothing.

## `tg_where`

- hash: 4133dde50a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Computes the bitmask of `yasc_tagged[tu]` values (including `YASC_TAG_OTHER` unless all satisfying values lie in a small `0..64` named range) consistent with `tag COND c`.

**Needs.**
1. `0 <= tu < yasc_ntagged`.
2. Any unnamed integer value satisfying `tag COND c` causes `YASC_TAG_OTHER` to be set (conservative over-approximation).

**Checked by.**
1. `tcc_ir_tag_check` (`L13614`) passes `t.ktu[key]` from valid `IRTagNote.tu`.
2. L13115-13133 sets named bits via `tg_holds`, and returns `m | YASC_TAG_OTHER` unless `cond` is `EQ`/`ULT`/`ULE` over a range `[lo, hi]` with `hi - lo <= 64` where every integer is a named value (`(uint32_t)c` safely falls back to `YASC_TAG_OTHER` for negative `c`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 17 of 22 lines of tg_where ran; not: 13114, 13123-13125, 13129, 13132.

**Open.**  Nothing.

## `tg_vl`

- hash: 3dc8e75d2b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index in `t->vl[0 .. t->nvl - 1]` matching vreg `vr` (a local or dispatch temp holding a copied tag), or `-1` if absent.

**Needs.**
1. `t` is non-null, and if `t->nvl > 0`, `t->vl` has `t->nvl` entries.

**Checked by.**
1. `tcc_ir_tag_check` (`L13518-13535`) grows `t.vl` on each addition; `tg_value_key` and `tg_instr` pass `t` after `t.vl` is built.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of tg_vl ran.

**Open.**  Nothing.

## `tg_value_key`

- hash: f35d26528e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the tag key index whose value `op` holds at instruction `i` (from copied-tag tracking `t->vl`, a direct memory read `tg_mem`, or precomputed temp map `t->tkey`), or `-1` if unknown.

**Needs.**
1. `t`, `t->ir`, `t->cfg`, and `st` are non-null, `st` has at least `t->nkeys + t->nvl` entries, and `0 <= i < t->cfg->num_instrs`.

**Checked by.**
1. L13148-13170 checks `irop_is_none(op)`, `vr >= 0`, `op.is_lval`, `TCCIR_DECODE_VREG_TYPE(vr)`, `j >= 0 && st[t->nkeys + j]`, and `p < t->ntemp`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 10 of 18 lines of tg_value_key ran; not: 13149, 13162-13170.

**Open.**  Nothing.

## `tg_unknown`

- hash: cbf2ea7414
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resets tag key `x` in `st` to unknown (`~0u`), marks all owned items of `x` as possibly owning and none released, and invalidates all `t->vl` locals/temps currently linked to `x`.

**Needs.**
1. `t` and `st` are non-null, `0 <= x < t->nkeys`, and `st` has size at least `2 * t->nkeys + t->nvl + t->nkeys` (`rel0 + t->nkeys`).

**Checked by.**
1. `tcc_ir_tag_check` (`L13560-13563`) sizes `cur`/`in`/`edge` to `rel0 + t.nkeys`; callers (`tg_forget_base`, `tg_instr`) pass `0 <= x < t->nkeys`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 8 lines of tg_unknown ran.

**Open.**  Nothing.

## `tg_forget_base`

- hash: 30d3c9dc0a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks every tag key in `t` sharing `base` (`tg_same_base`) as unknown in `st` via `tg_unknown`.

**Needs.**
1. `t`, `st`, and `base` are non-null, and `st` satisfies `tg_unknown`'s sizing.

**Checked by.**
1. Callers (`tg_instr` `L13296, L13324`) pass `&k` on stack and valid `t`/`st`; L13188 loops `0 <= i < t->nkeys`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of tg_forget_base ran; not: 13190.

**Open.**  `tg_forget_base` on base pointer reassignment or non-`keep` call was not triggered in `test_tg_union`.

## `tg_live_own`

- hash: 23038fe921
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the bitmask of owned members `k` of tag key `x` that may still own memory (`TG_OWN`) and whose variant `y->own_mask[k]` overlaps the active tag mask `st[x]`.

**Needs.**
1. `t` and `st` are non-null, `0 <= x < t->nkeys`, `0 <= t->ktu[x] < yasc_ntagged`, and `y->nown <= 32`.

**Checked by.**
1. `yasc_tagged_owned` (`struct.c:805`) caps `y->nown <= YASC_TAG_MAXOWN`; callers (`tg_instr` `L13343, L13354`) pass `0 <= j < t->nkeys`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 7 lines of tg_live_own ran; not: 13200.

**Open.**  Nothing.

## `tg_item_at`

- hash: 96e15d292e
- status: draft
- report: lifetime-tagged-union-same-offset-owned-variants.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Searches `t->keys[0 .. t->nkeys - 1]` for an owned member matching `k`'s base and offset (`t->keys[x].off - y->tag_rel + y->own_off[j] == k->off`), returning key index `x` and setting `*item = j`, or `-1`.

**Needs.**
1. `t`, `k`, and `item` are non-null.
2. When multiple variants in the same tagged union have owned members at the same offset (`y->own_off[0] == y->own_off[1]`), `tg_item_at` must distinguish which variant/member is accessed rather than always returning the first offset match (`j = 0`).

**Checked by.**
1. Callers (`tg_value_item` `L13227`, `tg_instr` `L13351`) pass valid `t`, `&k`, `&item`.
2. NOTHING (`L13212-13214` compares only `off`, causing missed dangling-member errors, missed leaks, and false-positive errors on second-variant owned members at the same union offset; verified with `test_tg.yc` and `test_tg2.yc`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 9 lines of tg_item_at ran.

**Open.**  See findings report: `tg_item_at` misattributes accesses/writes/releases of any second+ owned variant sharing an offset with an earlier owned variant.

## `tg_value_item`

- hash: ec8d85c18c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the encoded owned-item identifier (`x * YASC_TAG_MAXOWN + item + 1`) that `op` at instruction `i` was read from (directly via `tg_mem`+`tg_item_at`, or via `t->titem[p]`), or `0` if none.

**Needs.**
1. `t`, `t->ir`, and `t->cfg` are non-null, and `0 <= i < t->cfg->num_instrs`.
2. `tg_item_at` returns the accurate `item` when multiple variants share an offset.

**Checked by.**
1. L13224-13232 checks `irop_is_none(op)`, `op.is_lval`, `vr < 0`, `TCCIR_VREG_TYPE_TEMP`, `!t->titem`, `p < t->ntemp`, and `t->titem[p] > 0`.
2. NOTHING (inherits `tg_item_at`'s offset-only collision bug when two owned variants share an offset).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 10 lines of tg_value_item ran; not: 13225.

**Open.**  Same offset-collision limitation from `tg_item_at` (`test_tg.yc`).

## `tg_own_said`

- hash: 16fe8c342e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wlifetime` warning using `fmt` at `line` for each owned item bit `k` set in `live` of tag key `x`, formatting `y->own_name[k]` and `get_tok_str(y->tag_tok, NULL)`, when `t->report` is non-zero.

**Needs.**
1. `t` and `fmt` are non-null, `0 <= x < t->nkeys`, `0 <= t->ktu[x] < yasc_ntagged`, and `fmt` expects `(int line, const char *own_name, const char *tag_name)`.

**Checked by.**
1. L13238 checks `if (!t->report) return;`; callers (`tg_exit` `L13258`, `tg_instr` `L13343, L13354`) pass valid `x`, `y->nown`-bounded `live` masks, and matching 3-specifier format strings.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 7 lines of tg_own_said ran; not: 13242.

**Open.**  Warning emission (`live >> k & 1` at `L13241`) was not triggered in the clean probe.

## `sc_leak_ex`

- hash: b9481b32d0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wlifetime` leak diagnostic for tracked item `x` at `line` (`where`), aggregating variable-index and multi-index array classes once per `c->lgen` when `agg` is non-zero.

**Needs.**
1. `c` is non-null, `0 <= x < c->ni`, and `c->cur`, `c->it`, `c->cls`, `c->untracked`, `c->kind` are valid for `x`.
2. If `c->kind[x] == SC_K_VIT || ((full & SC_VIA) && k >= 0 && agg)`, `k` (`c->cls[x]`) must be `0 <= k < c->nslot` so `c->multi[k]` and `c->ldone[k]` are in bounds.
3. For a variable-indexed class (`c->kind[x] != SC_K_VIT`, `(full & SC_VIA) && k >= 0 && agg`, `!own_name`), `sc_first_vit(c, k)` must find a valid vitem (`>= 0`).
4. `name` and `sc_what(c, x)` are non-null NUL-terminated strings.

**Checked by.**
1. Callers (`sc_leak`, `sc_leak_point`) pass `x` in `[0, c->ni)`; L11417 skips `c->kind[x] == SC_K_RES`.
2. L11421 checks `k >= 0` on the non-`SC_K_VIT` branch; for `SC_K_VIT`, `sc_make_vitem` sets `cls[w] = e0` with `0 <= e0 < nslot`.
3. L11438–11440 checks `if (v < 0) return;`.
4. `c->it[x].name` is populated in `tcc_ir_slot_check` / `sc_make_vitem`; `sc_what` always returns a string literal.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 25 lines of sc_leak_ex ran; not: 11419-11421, 11425-11442, 11445-11447.

**Open.**  Diagnostic emission (`L11447`) and `own_name` aggregation were not triggered because `probe.yc` is leak-free.

## `sc_leak`

- hash: 31f3c23aaa
- status: draft
- report: lifetime-out-param-member-address-writes-every-item.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Calls `sc_leak_ex(c, x, line, where, 0)` to report an immediate (non-aggregated) leak of item `x` at `line`.

**Needs.**
1. All preconditions of `sc_leak_ex` with `agg = 0`.
2. Caller `sc_block` (`outown_out` branch) only passes items actually at the target address when `&local.member` is passed to an out-parameter.

**Checked by.**
1. L11453 delegates directly to `sc_leak_ex`.
2. NOTHING: `sc_block` (`lifetime.c:11986-11992`) passes every item of the local's frame object when `sc_addr` succeeds (`lifetime-out-param-member-address-writes-every-item.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 3 of 3 lines of sc_leak ran.

**Open.**  See `lifetime-out-param-member-address-writes-every-item.md`.

## `sc_use`

- hash: b6ba435c45
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a `-Wlifetime` use-after-move or use-after-free/release warning if item `x` may have been moved (`SC_MOVED`) and is not masked by `SC_VAGUE`.

**Needs.**
1. `c != NULL`, `0 <= x < c->ni`, and `c->cur`, `c->it`, `c->move_drop` are valid at `x`.
2. `c->it[x].name` and `sc_freed(c, x)` are valid strings.

**Checked by.**
1. Callers (`sc_move`, `sc_self_arg`, `sc_block`) pass valid item indices `0 <= x < c->ni`.
2. `c->it[x].name` is initialized by slot setup; `sc_freed` returns `"released"` or `"freed"`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 6 lines of sc_use ran; not: 11460-11461.

**Open.**  The warning-emission branch (`st & SC_MOVED`) was not triggered by the clean `probe.yc`.

## `sc_guard_var`

- hash: f53eabb802
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 and stores the vreg into `*v` when `op` is the value (not address) of an integer local variable or parameter whose address is not taken; otherwise returns 0.

**Needs.**
1. `ir != NULL` and `v != NULL`.
2. `op` is not a `volatile` variable whose value could change between guard and use.

**Checked by.**
1. Caller `sc_find_guards` (`L11495-11496`) passes `c->ir` and local `&va`/`&vb`.
2. L11468 checks `!irop_is_none(op)`, `irop_is_vreg_value(op)`, `!lt_is_addr(op)`, `*v >= 0`; L11471 checks `VAR`/`PARAM` and `!lt_vreg_addrtaken(ir, *v)` (no volatile check: NOTHING).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of sc_guard_var ran; not: 11469.

**Open.**  `volatile` non-addrtaken guard variable behavior was not checked.

## `sc_find_guards`

- hash: 46dd780339
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans CFG blocks ending in `CMP va, vb` followed by `JUMPIF ==`/`!=` to record `(va, vb, target_block)` triples in `c->dg` where `va != vb` holds throughout `target_block`'s dominated region without either variable being written.

**Needs.**
1. `c->ir` and `c->cfg` are valid, `c->n` equals `ir->next_instruction_index`, and `c->cfg->instr_to_block` maps `[0, c->n)`.
2. `target_block` (`s`) has no hidden CFG entries (computed goto `&&l`, `asm goto`) not counted in `num_preds`.

**Checked by.**
1. L11489–11518 checks `num_succs == 2`, `JUMPIF`/`CMP`, `num_preds == 1`, and no writes to `va`/`vb` in dominated blocks.
2. NOTHING beyond `num_preds == 1` (exposed to `hidden-entry`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 38 of 40 lines of sc_find_guards ran; not: 11504, 11518.

**Open.**  Hidden CFG entries and `TOK_EQ` early-return guard form were not probed separately.

## `sc_distinct`

- hash: 94f4a20652
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if any recorded `(i, j, s)` guard in `c->dg` has its guard-target block `s` dominating the current instruction's block `c->cfg->instr_to_block[c->at]`, else returns 0.

**Needs.**
1. `0 <= c->at < c->n` and dominators were computed when `c->ndg > 0`.

**Checked by.**
1. `sc_block` sets `c->at = i` in range; `sc_find_guards` (`L11506`) computes dominators before appending to `c->dg`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 7 lines of sc_distinct ran; not: 11532-11533.

**Open.**  nothing

## `sc_move`

- hash: 6fe7388b76
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Marks item `x` as `SC_MOVED` (recording `line` and `drop`, and `SC_VIA` for vitems), reporting use-after-move or double-free if already moved, and conservatively marks possibly-aliasing vitems `w` of the same class as `SC_MOVED`.

**Needs.**
1. `c != NULL`, `0 <= x < c->ni`, and `c->cur`, `c->kind`, `c->it`, `c->cls`, `c->vivr`, `c->vdelta`, `c->move_line`, `c->move_drop` are allocated.
2. When `c->kind[x] == SC_K_VIT`, `c->nslot + c->nvit <= c->ni` and `c->at` is valid for `sc_distinct`.

**Checked by.**
1. Callers (`sc_self_arg`, `sc_block`) pass valid item indices `x`.
2. `tcc_ir_slot_check` sets `c->ni >= nslot + nvit` and `sc_block` sets `c->at = i`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 15 of 18 lines of sc_move ran; not: 11542-11543, 11546.

**Open.**  Diagnostic emission (`L11542-11546`) and non-distinct aliasing propagation (`L11561-11565`) were not triggered by the clean `probe.yc`.

## `sc_handed`

- hash: 2ae856c389
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks an owned member `x` of a local struct handed to a method's `self` parameter (`call`), warning if it is moved/freed (when `!drop`, returning 1) or uninitialized (when `!(st & SC_MOVED)`, returning 0).

**Needs.**
1. `c != NULL`, `0 <= x < c->ni`, `call != NULL`, and `c->cur`, `c->it`, `c->move_drop` are valid at `x`.
2. Caller `sc_self_arg` handles `drop == 1` via `sc_move`.

**Checked by.**
1. `sc_self_arg` passes valid `x` and non-null `call`.
2. L11578 skips the moved warning when `drop` is 1; `sc_self_arg` (`L11610-11611`) calls `sc_move(c, x, 1, line)`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 15 lines of sc_handed ran; not: 11580-11584, 11587-11588.

**Open.**  Warning branches (`L11578-11589`) were not triggered by the valid `probe.yc`.

## `sc_self_arg`

- hash: 46d856a245
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Updates every tracked item `x` inside the local object containing frame offset `off` when `&local` is passed as `self` (`sk == 3` drop, `2` const view, `1` mutable view) to `call` at `line`.

**Needs.**
1. `c != NULL`, `call != NULL`, and `sk` is 1, 2, or 3.

**Checked by.**
1. Callers (`sc_block` L11923, L11973) pass valid `sk` (1, 2, or 3) and `&fake`/`call`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 18 of 21 lines of sc_self_arg ran; not: 11605-11606, 11615.

**Open.**  `LTV_OBJECT` branch (`L11603-11607`) was not included in `probe.yc`.

## `sc_null_said`

- hash: 159d02aab4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero when item `x` may be null/invalid (`SC_N_NULL`), has not been moved (`!(cur[x] & SC_MOVED)`), and is not a vague item that may also be set (`!((cur[x] & SC_VAGUE) && (cur[x] & SC_N_SET))`).

**Needs.**
1. `c != NULL` and `0 <= x < c->ni`.

**Checked by.**
1. Callers (`sc_block` L11948, L12064) check `x >= 0` before calling `sc_null_said`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 2 of 2 lines of sc_null_said ran.

**Open.**  nothing

## `sc_ranges`

- hash: b8db41cdfd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the bitwise OR of states (excluding `SC_VIA`) across all variable-bound (`exact == 2`) loop range entries in class `k` overlapping `[lo, hi]`, skipping `except`.

**Needs.**
1. `c != NULL`, `st != NULL`, and `pr->rng < c->ni`, `0 <= pr->vit < c->ni` for all `exact == 2` pairs.

**Checked by.**
1. `tcc_ir_slot_check` (`L12761-12795`) allocates `pr->rng` within `c->ni` and `pr->vit` from `sc_make_vitem`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 7 lines of sc_ranges ran.

**Open.**  Multiple overlapping `exact == 2` ranges with distinct `broot`/`lo` in the same class were not tested.

## `sc_join_range`

- hash: 86393e64b9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Joins (bitwise ORs, clearing `SC_VIA`) the states in `st` of all constant slots in class `k` with index in `[lo, hi]` together with any overlapping variable-bound loop ranges from `sc_ranges`.

**Needs.**
1. `c != NULL`, `st != NULL`, and `0 <= k < c->nslot`.

**Checked by.**
1. Callers (`sc_join`, `sc_trip_start`) only pass `k = c->cls[v]` for vitems `v` (`k >= 0`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of sc_join_range ran.

**Open.**  nothing

## `sc_fold_ranges`

- hash: 62f1d40fa6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Folds every non-zero variable-bound (`exact == 2`) loop range state in class `k` into all constant slots of class `k` within `[pr->lo, pr->hi]`, propagating `move_drop` and `SC_VIA`, then clears `st[pr->rng]`.

**Needs.**
1. `c != NULL`, `st != NULL`, `k >= 0`, and `c->move_drop` has length `>= c->nslot`.

**Checked by.**
1. Callers (`sc_const_elem` L11321, `sc_loop_edge` L11803) ensure `k >= 0`; `tcc_ir_slot_check` allocates `c->move_drop` of size `c->ni + 1`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 12 lines of sc_fold_ranges ran; not: 11669-11676.

**Open.**  Folding a non-zero `exact == 2` range via `sc_const_elem` was not separately tested.

## `rs_frame_obj`

- hash: 8cbbf72c41
- status: draft
- report: restrict-member-borrow-whole-object-false-error.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index `k` of the frame object in `ir->frame_objs` whose offset range `[o[0], o[0] + max(o[1], 1))` contains `off`, or `-1` if none matches.

**Needs.**
1. `ir != NULL` and `ir->frame_objs` has at least `FRAME_OBJ_WORDS * ir->frame_obj_count` entries.
2. Callers needing member-level granularity (e.g., `r = s.a` vs `s.b[0] = x`) cannot rely solely on whole-object frame bounds (`restrict-member-borrow-whole-object-false-error.md`).

**Checked by.**
1. Callers (`rs_source` L10804, `rs_touches` L10843) pass `c->ir`; `ir->frame_obj_count` is maintained by the frontend.
2. NOTHING: `rs_frame_obj` maps any offset within a local struct to the whole frame object (`restrict-member-borrow-whole-object-false-error.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 6 lines of rs_frame_obj ran; not: 10789.

**Open.**  See `restrict-member-borrow-whole-object-false-error.md`.

## `rs_source`

- hash: b7b6952cc4
- status: draft
- report: restrict-view-defined-by-add-not-checked.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Traces operand `op` backwards up to 6 intra-block definitions through `ASSIGN`, `LEA`, `ADD`, `SUB`, and vreg-value `LOAD` instructions (marking `chain[j] = 1`), returning the source variable/parameter vreg (`>= 0`), `-2 - frame_obj_idx`, or `-1` if unresolved.

**Needs.**
1. `ir != NULL`, `cfg != NULL`, `chain != NULL` (length `>= ir->next_instruction_index`), and `0 <= i < ir->next_instruction_index`.
2. Caller `tcc_ir_restrict_check` also invokes `rs_source` (or handles self-advancing `r`) when `r` itself is defined by `ADD`/`SUB` (`restrict-view-defined-by-add-not-checked.md`).
3. Chain depth `<= 6` and intra-block def window (`IX_REACH`) cover the pointer calculation.

**Checked by.**
1. Caller `tcc_ir_restrict_check` (`L10899`) passes valid `ir`, `cfg`, `i`, and `chain` allocated to `n + 1`.
2. NOTHING: `tcc_ir_restrict_check` (`L10897-10900`) only calls `rs_source` for `ASSIGN`, `LEA`, and `LOAD`, dropping `r = buf + i` and `r = r + 1` (`restrict-view-defined-by-add-not-checked.md`).
3. Depth `6` and `ix_def` conservatively return `-1` if exceeded.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 26 lines of rs_source ran; not: 10807-10808, 10811-10828.

**Open.**  See `restrict-view-defined-by-add-not-checked.md` and `restrict-member-borrow-whole-object-false-error.md`.

## `rs_touches`

- hash: 1e49c92e86
- status: draft
- report: restrict-member-borrow-whole-object-false-error.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if operand `op` directly names `key` (by vreg when `key >= 0`, or by matching frame object `-2 - key` when `key < -1` and `op` is a local stack offset/address), else 0.

**Needs.**
1. `ir != NULL` and `key != -1` (`key >= 0` is a vreg, `key <= -2` encodes frame object `-2 - key`).
2. Comparing whole frame objects must not conflate disjoint struct members (`restrict-member-borrow-whole-object-false-error.md`).

**Checked by.**
1. Caller `tcc_ir_restrict_check` (`L10906`) ensures `key != -1`.
2. NOTHING: L10843 compares whole `rs_frame_obj` IDs (`restrict-member-borrow-whole-object-false-error.md`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  See `restrict-member-borrow-whole-object-false-error.md`.

## `rs_in_inline`

- hash: 101160fad4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction index `i` falls inside any inlined-callee instruction interval `[lt_inl[2*k], lt_inl[2*k+1])`, else 0.

**Needs.**
1. `ir != NULL` and `ir->lt_inl` holds at least `2 * ir->lt_nb_inl` entries.

**Checked by.**
1. Caller `tcc_ir_restrict_check` (`L10954`) passes `ir`; `ir->lt_inl` is maintained alongside `ir->lt_nb_inl`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  nothing

## `rs_name`

- hash: a85470cac0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the source name of restrict target `key` (looking up `lt_vars` for `key >= 0`, or formatting `lt_fnames` for frame object `-2 - key` into `buf`), or `NULL` if unnamed.

**Needs.**
1. `ir != NULL`, `key != -1`, and if `key < -1`, `-2 - key < ir->frame_obj_count` and `buf != NULL` with `size > 0`.

**Checked by.**
1. Caller `tcc_ir_restrict_check` (`L10906`, `L10958`) guarantees `key != -1` from `rs_source` and passes `char buf[64]`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  `rs_name` is only called when emitting a restrict-violation warning, which the clean `probe.yc` does not trigger.

## `sc_item_at`

- hash: 1f9a16eb80
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index `i` in `[0, c->nslot)` of the tracked constant slot whose frame offset equals `off`, or `-1` if none exists or it is untracked.

**Needs.**
1. `c != NULL` and `c->it` / `c->untracked` have at least `c->nslot` entries.

**Checked by.**
1. `tcc_ir_slot_check` initializes `c.it` and `c.untracked` for `c.nslot`; callers (`sc_access` L11347, L11351) pass frame offsets from `IROP_TAG_STACKOFF` or `c->tfa[pos]`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of sc_item_at ran.

**Open.**  nothing

## `sc_temp`

- hash: 7cf7c4b0ba
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the temporary-variable position (`pos`) of operand `op` if `op` holds a `TCCIR_VREG_TYPE_TEMP` vreg within `[0, c->ntemps)` and its generation matches `c->gen`, else `-1`.

**Needs.**
1. `c != NULL` and `c->tgen` has at least `c->ntemps` entries.

**Checked by.**
1. L11274–11275 checks `v >= 0`, `TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP`, `pos < c->ntemps`, and `c->tgen[pos] == c->gen`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 6 of 6 lines of sc_temp ran.

**Open.**  nothing

## `sc_addr`

- hash: 44e86fbdbe
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  If `op` evaluates to a constant frame address (not at a variable index), stores the frame offset in `*off` and returns 1; otherwise returns 0.

**Needs.**
1. `c != NULL`, `c->ir != NULL`, and `off != NULL`.

**Checked by.**
1. L11284 checks `irop_is_none(op)`; L11286 checks `lt_is_addr(op) && irop_get_vreg(op) < 0`; L11291 checks `!op.is_lval`, `sc_temp >= 0`, `c->tfa[pos] != SC_NOADDR`, and `c->tix[pos] < 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 9 of 10 lines of sc_addr ran; not: 11285.

**Open.**  nothing

## `sc_vitem`

- hash: 1533b21457
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Finds the tracked vitem index for the array element at `fa + (ix + d) * isc` by locating a class element at `fa` with element size `isc` and matching `(cls, ix, d + idx)`, returning `-1` if not found or untracked.

**Needs.**
1. `c != NULL`, `isc > 0` (to avoid matching non-array items with `esize == 0`).

**Checked by.**
1. Callers (`sc_access` L11354, `sc_ix_addr` L11380) pass `c->tisc[pos]` produced by `ix_scaled_d` (only positive scale); L11305 matches `c->it[x].esize == isc && c->cls[x] >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 8 of 9 lines of sc_vitem ran; not: 11310.

**Open.**  nothing

## `sc_const_elem`

- hash: 135dba2fb5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  When constant-index slot `x` is accessed, folds any `exact == 2` ranges of its class into the constant slots and flushes/refreshes any non-loop vitem of the same class that was modified (`SC_VIA`), returning `x`.

**Needs.**
1. `c != NULL`, and if `x >= 0`, `x < c->nslot` and `c->cls[x] < c->nslot`.

**Checked by.**
1. L11321 and L11325 guard on `x >= 0` and `c->cls[x] >= 0`; `sc_item_at` returns `< c->nslot`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 7 of 12 lines of sc_const_elem ran; not: 11330-11335.

**Open.**  Flushing a modified non-loop vitem (`SC_VIA` at L11328–11336) during a subsequent constant-index access was not separately probed after `b[i]` was written.

## `sc_access`

- hash: 679a817e2c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves a memory lvalue operand `op` to its tracked constant slot (via `sc_const_elem`) or variable-index vitem (refreshing un-modified non-loop vitems while preserving `SC_MOVED`), returning `-1` if untracked or index-modified.

**Needs.**
1. `c != NULL`, `c->ir != NULL`, and `0 <= c->at < c->n`.

**Checked by.**
1. L11344 checks `irop_is_none(op) || !op.is_lval`; L11352 checks `!ix_written(..., c->at, c->tix[pos])`; L11359 checks `v >= 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 17 of 20 lines of sc_access ran; not: 11351-11353, 11366.

**Open.**  Refreshing a non-loop vitem while preserving `moved` (`L11360-11367`) was not hit cleanly without a subsequent warning, though `b[i]` after `b[0]` exercises the non-moved refresh path.

## `sc_ix_addr`

- hash: 2852ab5337
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the vitem index for a non-lvalue operand `op` holding the address of a variable-indexed array element whose index has not been written since, or `-1` otherwise.

**Needs.**
1. `c != NULL`, `c->ir != NULL`, and `0 <= c->at < c->n`.

**Checked by.**
1. L11377–11378 checks `irop_is_none(op)`, `op.is_lval`, `sc_temp >= 0`, `c->tfa[pos] != SC_NOADDR`, `c->tix[pos] >= 0`, and `!ix_written`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 4 of 5 lines of sc_ix_addr ran; not: 11379.

**Open.**  nothing

## `sc_value`

- hash: 76bdb08418
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the tracked item index whose value `op` holds—either from `c->titem[pos]` when `op` is a valid non-lvalue temp, or by calling `sc_access(c, op)` for a folded memory read.

**Needs.**
1. `c != NULL`.

**Checked by.**
1. L11386 checks `!op.is_lval` and `sc_temp(c, op) >= 0`; otherwise delegates to `sc_access`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): 5 of 5 lines of sc_value ran.

**Open.**  nothing

## `sc_freed`

- hash: 881f2cc0d5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `"released"` if item `x` is a handle or object (`LTV_HANDLE | LTV_OBJECT`), or `"freed"` otherwise.

**Needs.**
1. `c != NULL` and `0 <= x < c->ni`.

**Checked by.**
1. Callers (`sc_use`, `sc_move`, `sc_handed`) only invoke `sc_freed` for valid `x` when reporting a use-after-release/double-free.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Not triggered at runtime by `probe.yc` because `probe.yc` has no double-free or use-after-free.

## `sc_first_vit`

- hash: 73cae07079
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index of the first vitem in `c->nslot .. c->nslot + c->nvit - 1` belonging to class `k`, or `-1` if none exists.

**Needs.**
1. `c != NULL` and `c->cls` has at least `c->nslot + c->nvit` entries.

**Checked by.**
1. `tcc_ir_slot_check` allocates `c->cls` of size `cap >= nslot + SC_MAX_VIT`; caller `sc_leak_ex` (`L11439`) handles `< 0`.

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Not reached at runtime by `probe.yc` because `probe.yc` does not leak any variable-indexed array element.

## `sc_what`

- hash: 1d1a850859
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `"a handle"`, `"what it holds"`, or `"memory"` describing the resource kind owned by item `x`.

**Needs.**
1. `c != NULL` and `0 <= x < c->ni`.

**Checked by.**
1. Callers (`sc_leak_ex`, `sc_leak_point`) pass valid tracked item indices `x` (excluding `SC_K_RES`).

**Tried.**  `probe.yc` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  Not reached at runtime by `probe.yc` because `probe.yc` has no leaks.

## `lt_free_records`

- hash: 4e59e9cc0d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial cleanup helper: frees all heap-allocated `lt_*` arrays on `ir` and resets their pointers and counts to zero.

**Needs.**  None beyond the types (all `lt_*` arrays in `TCCIRState` are owned by `ir` and no longer read after freeing).

**Checked by.**  `lifetime.c`: 1464-1553; callers `tcc_ir_lt_free` (1581) and early-exit at 6403; `tccir.h`: 1025-1144.

**Tried.**  Ran 89/89 lines in all 36 `same`-judged programs.

**Open.**  Nothing.

## `lt_takes_return`

- hash: 1adb40868f
- status: draft
- report: lifetime-takes-return-inlined-takes-false-error.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Checks and updates `LTV_TAKEN` (`takes(p)`) parameter ownership states across `!T` error returns, `takes(p, ok: ...)` status returns, and nullable-pointer returns (including multi-context collection `take_mode 1`/`2`), emitting diagnostics when a failure/null return leaves a moved/freed parameter.

**Needs.**
1. On `!T` error returns (`ret_err`), failure leaves `p` unowned by caller (`LT_UNINIT`) and warns if `p` was moved/freed; normal return keeps `p` owned to catch leaks.
2. On `takes(p, ok: ...)` (`ret_status`), forwards `takes` calls with matching `ret_status`, clears on failure (`cls == 0`) with warning if moved, and warns on unknown status (`cls < 0`).
3. On pointer returns, recognizes both direct `takes` call results and forwarded variables (`taken_by`), as well as inlined `takes(p)` callee results.
4. Multi-context returns (`take_mode == 1/2`) join `take_exit` and `take_bad` across contexts before updating `c->cur` and reporting.

**Checked by.**
1. `lifetime.c:5583-5616`.
2. `lifetime.c:5617-5645` and `lt_status_class` (`lifetime.c:5519-5571`).
3. Partial: `lifetime.c:5646-5681` handles `rcall` and `rvar`, but NOTHING links an inlined `takes(p)` callee's result (`l2_takes_return.c` -> `hit` at `-O1`/`-O2`/`-Os`).
4. `lifetime.c:5682-5701` and `lifetime.c:7235-7256`.

**Tried.**  `l2b_takes_ok.c` (`same`, 70/93 lines) exercised `!T`, `ok: 0`, and pointer `takes(p)` return paths; `l2_takes_return.c` (`hit`) broke (3).

**Open.**  Nothing beyond `lifetime-takes-return-inlined-takes-false-error.md`.

## `un_addr_insn`

- hash: 9ca1200518
- status: draft
- report: lifetime-un-addr-undefined-pointer-deref-silent.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Handles instructions in yasc uninitialized-variable checking that take a tracked variable's address into a temp, store through `*t`, or pass `&v` to an `in`/`inout`/`?out`/`out` parameter (real or inlined).

**Needs.**
1. Taking `&v` into a temp (`t = &v`) defers checking if `t` only feeds `out`/`?out`/`*t = val` (or yasc parameters for `= undefined`), and reports an error if `v` (even when `= undefined`) escapes to a pointer variable, dereference load, or untracked use (`tuse & 2`).
2. Store through `*t` (`*t = val`) checks `src1` first and then marks `v` initialized.
3. Passing `&v` to `in`/`inout` warns for `= undefined` (`un_report_param`) or checks `un_addr` otherwise; passing `&v` to `?out` sets `s` without clearing `u`; passing `&v` to `out` clears `u` and sets `s`.
4. Inlined `in`/`inout` parameter bindings must also be checked like `FUNCPARAMVAL` (`yasc-undefined-address-to-inlined-in-param-not-reported.md`).

**Checked by.**
1. Partial: `lifetime.c:7638-7650` calls `un_addr`, but NOTHING in `un_addr` (`lifetime.c:7500-7505`) reports when `var->yundef` is set and it clears `c->u &= ~bit` (`l3_un_addr.c` -> `o0`).
2. `lifetime.c:7652-7664`.
3. `lifetime.c:7666-7701`.
4. Open report `yasc-undefined-address-to-inlined-in-param-not-reported.md`.

**Tried.**  `l3c_un_addr_ok.c` (`same`, 34/42 lines) and `l3b_un_addr_c_call.c` (`o0` only on missing prototype/const warning; `c_read(&x)` and `__builtin_add_overflow(..., &res)` worked); `l3_un_addr.c` (`o0`) broke (1).

**Open.**  See also `docs/bugs/yasc-undefined-address-to-inlined-in-param-not-reported.md`.

## `un_agg_check`

- hash: c750ec3c45
- status: draft
- report: lifetime-un-agg-inlined-in-param-not-reported.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Runs a forward bitvector dataflow over the CFG (32 aggregates per pass) to diagnose `= undefined` arrays, structs, and unions read or passed to `in`/`inout` parameters before any write.

**Needs.**
1. Disables overlapping sibling-scope aggregates sharing stack slots so reads/writes do not alias across objects.
2. Maps each single-definition address temp (and `+`/`-` offset temp) to its aggregate index in `c.tagg`, clearing `c.tagg[t]` if `t` has multiple definitions.
3. Propagates `in_u`/`in_s` to fixpoint (including back-edge re-declarations) and reports definite uninitialized reads (`u & !s`) and `in`/`inout` arguments (both real calls and inlined callee parameter bindings).
4. Frees `c.tagg` and resets `ir->un_aggs` / `ir->un_nb_aggs`.

**Checked by.**
1. Partial: `lifetime.c:8146-8150` zeroes `size` in place inside the nested loop, which can miss a 3rd overlapping object if the first two already zeroed each other.
2. Partial: `lifetime.c:8161-8184` sets `c.tagg[t] = a` in `pass 0` when `ndef[t] == 1` and never clears it when `ndef[t]` becomes `2`.
3. Partial: `ua_block` (`lifetime.c:8109-8126`) checks `FUNCPARAMVAL`, but NOTHING checks bindings to inlined `in`/`inout` parameters (`l4b_agg_more.c` -> `hit` at `-O1`/`-O2`/`-Os`). Also back-edge re-declaration is open report `ua-decl-not-reapplied-on-loop-back-edge.md`.
4. `lifetime.c:8247-8250`.

**Tried.**  `l4c_agg_siblings.c` (`same`, 81/90 lines) and `l4_un_agg.c` (`(struct S){1, 2}` literal assign ok); `l4b_agg_more.c` (`hit`) broke (3).

**Open.**  See `docs/bugs/ua-decl-not-reapplied-on-loop-back-edge.md` and `docs/bugs/yasc-undefined-address-to-inlined-in-param-not-reported.md`.

## `lt_return_local_check`

- hash: 76e6bde057
- status: draft
- report: lifetime-return-local-ternary-right-arm-silent.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Scans the raw IR linearly to track frame addresses (direct, offset, alloca, or returned through a borrowing call) in temporary vregs and warns on `RETURNVALUE` under `-Wreturn-local-addr`.

**Needs.**
1. Recognizes local addresses (`lt_is_addr`, `lt_lea_of_local`, `lt_alloca_load`) and tracks them through `ASSIGN`, `LEA`, `LOAD` (alloca), `ADD`/`SUB` (pointer + offset), and `borrows(...)` call results.
2. Preserves frame-address tracking when a temporary is defined on multiple CFG arms (e.g. `k ? NULL : &x`).
3. Emits `-Wreturn-local-addr` on `RETURNVALUE` with callee attribution when `f1 >= 2`.

**Checked by.**
1. `lifetime.c:8288-8323`.
2. NOTHING — `lifetime.c:8322` overwrites `frame[dest]` linearly in instruction order, so `k ? NULL : &x` clears `frame[T2]` to `0` at the merge `T2 <-- T1` (`l5_return_local.c` -> `o0`).
3. `lifetime.c:8298-8307`.

**Tried.**  `l5b_ret_local_borrow.c` (`same`, 45/49 lines) verified borrowed-call attribution; `l5_return_local.c` (`o0`) broke (2).

**Open.**  In `ADD`/`SUB` (`lifetime.c:8318`), `SUB` of two frame addresses `f1` and `f2` keeps `f1` instead of treating pointer difference as an integer.

## `tcc_ir_null_deref_check`

- hash: 95098062d6
- status: draft
- report: lifetime-null-deref-folded-offset-missed-opt.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Walks each basic block of the optimized IR to track intrablock `NULL + offset` values (`< 4096`) in non-address-taken vregs and emits `-Wnull-dereference` (at most once per line across the last 16 lines) when dereferenced, while ignoring non-zero literal MMIO addresses.

**Needs.**
1. Excludes address-taken variables/temps (`taken[slot]`) so external modifications cannot leave stale null facts.
2. Recognizes both literal `0` dereferences and `NULL + offset` (`< 4096`), even after constant propagation folds `0 + offset` into `#offset`.
3. Skips non-zero literal MMIO addresses (`*(volatile T *)0x40`).
4. Deduplicates warnings per source line and skips unreachable blocks.

**Checked by.**
1. `lifetime.c:14879-14903`.
2. Partial: `lifetime.c:14933-14938` and `14955-14967` track `ASSIGN 0` + `ADD off` at `-O0`, but NOTHING preserves `NULL + off` once `cprop` folds `0 + 4` to `#4` at `-O1`+ (`l6a_null_deref.c` -> `hit`).
3. `lifetime.c:14935` (`known = addr == 0`).
4. `lifetime.c:14939-14945` (16-line ring deduplication).

**Tried.**  `l4c_agg_siblings.c` (`same`, 70/86 lines) and `l1c_inline_ok.c` (`same`, 70/86 lines); `l6a_null_deref.c` (`hit`) broke (2); `l6b_null_dead.c` (`o0`) confirmed `-O0` visits unpropagated `if (x)` with `x = 0` (`-O2` clean).

**Open.**  Line 14936 requires `irop_get_tag(op) == IROP_TAG_VREG`, so a direct dereference encoded as `IROP_TAG_STACKOFF` with `vreg >= 0` would be missed; `LOAD` from a null-tracked `VAR` (as opposed to `ASSIGN`) is also not propagated at line 14955.
