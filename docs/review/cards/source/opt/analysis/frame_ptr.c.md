# source/opt/analysis/frame_ptr.c

## `fp_build`

- hash: 34e52769ed
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Builds the flow-insensitive points-to facts of one flat IR function: for every TEMP and VAR node, which frame object (a VAR whose address a LEA takes, or an anonymous StackLoc whose address is materialised into a TEMP) it may hold the address of (none / one / MANY, exact or inexact), per object whether anything reads it (through a pointer, by name, or in a way the facts cannot follow), and how many instructions define each node.

**Needs.**
1. Every vreg named by any operand slot (dest, src1, src2, accum) lies inside ntmp/nvar, so no node is silently outside the tables (fp_node returns -1 and a use of it is then ignored).
2. Every instruction that puts an object's address into a node is a seed (LEA of a VAR, address of an anonymous StackLoc into a TEMP) or a tracked copy (ASSIGN/LOAD/STORE/ADD/SUB from src1); any other flow of the address leaves the node's facts untouched, so each such use of the address must be counted as a read.
3. Every definition of a node by something that is no tracked address (including a def through a non-copy op, a copy from an untracked source, a copy from an inexact node) flags the node inexact, and inexact reaches the object.
4. Every use of a node that may hold an address counts as a read of its object, except the source of a tracked copy and the base of a non-volatile STORE/STORE_INDEXED; a MANY node's use reads every object (read_all).
5. A VAR read by name anywhere but as the LEA operand sets var_direct_read, so a consumer never deletes a VAR some instruction reads.
6. node_defs counts every instruction that defines the node (capped at 2), since dead_lea_store trusts "1".
7. An object created by an address def into a TEMP stands for the TEMP, not for the slot: a TEMP seeded with two different slots has one object, and every consumer must read "object" as "this TEMP".
8. An address materialised into a VAR (anonymous StackLoc into a VAR dest) makes no object and no node fact; consumers must therefore treat every such instruction as an address-taking read of the slot.
9. The fixpoint terminates (join is monotone: NONE -> obj -> MANY, inexact 0 -> 1).
10. A LEA whose src1 is an lval VAR (line 67) names the VAR's address, not the pointer value the VAR holds.
11. The cache entry the caller reuses (n instructions, opt_generation) describes the current IR.

**Checked by.**
1. frame_ptr.c 151-172 (all four slots scanned, max taken over TEMP and VAR positions); hidden operands: none known (call ids, SELECT condition, indexed scale are immediates).
2. 242-251 (non-copy defs: join NONE inexact) plus 286-290 (every src use that is not the tracked copy reads) plus 292-303.
3. 242-251, 254-256, 88 (copy into a non-node: source use counts as read, ir_opt_frame_ptr_copy_src), 91-93 (source must be a vreg value).
4. 285-303; volatile base at 300; read_all at 113-114.
5. 279-283 -- but only in the source slots: a VAR in the DEST slot used as a deref base (`V***DEREF*** <-- x`) is not counted (see Open).
6. 200-201 (every has_dest op whose dest is a node); STORE_INDEXED/POSTINC are excluded by fp_defines at 51 on purpose.
7. NOTHING in fp_build (lines 216-225 share one object per TEMP by design); the consumers' guard is def_tmp == 1 / node_defs == 1 (dse.c 1010-1019, dead_lea_store.c 140-148). Tried below.
8. 218-219 (VAR dest -> `continue`, no fact); consumers: dse.c 807-830 only skips the range marking when the dest is a TEMP object.
9. 120-144 (monotone), 233-253.
10. NOTHING.
11. frame_ptr.c 323-335 (generation + n); caller engine/pipeline_run.c 81, ctx.c 73.

**Tried.**
- 7: dse/dead_lea_store with a TEMP seeded with two slots (`p = c ? A : B`, k2.c) and a VAR that also gets a direct Addr[slot] def (k1.c, k3.c): same.
- 10: `&*p`, `&p->arr`, `&(*p).b`, `p->arr` on a pointer VAR (d1.c): the frontend never emits LEA of an lval VAR, nor did any pass in the dumps; not judgeable.
- 5: VAR as deref base in the dest slot: the frontend/passes always route through `T <-- V [ASSIGN]` first (g1..g4.c); no program produced the shape.
- 2/3/4 (reads and inexact): hand programs for address through a pointer-to-pointer, inexact phi with a parameter (a1/a2.c), address stored in a struct, array walked by p++, address through a call/global, escape through `*pp = &x`: same (b1-b3, c1-c2, e1-e4).
- 1-4, 6, 7: four random generators (4800 programs, locals A/B/C arrays plus scalars x/y, pointers p/q/pp, ternary/inlined-id/pick pointer sources, &x/&y, stores through all of them, volatile-call sinks, loops, ifs; with ptr_local_fwd and const_var_prop switched off on both sides because of the bug below). No divergence at all. The 8 hits seen with those two on (gen3: s48 s167 s325 s632 s685 s909 s1102 s1191) stay hits with dead_addrvar,dse,dead_lea_store switched off, so fp_build is not the cause; s167/s325 reduce to r1.c = stackoff-indexed-base-cse-counts-no-store-def.md.
- Line coverage over the fuzz: 104 of 115 lines per program; the unreached lines are the VAR-LEA branch (208-214) in the array-only generators, covered once the &x/&y generator ran.

**Open.**
- Items 5 and 10 are unguarded in fp_build but I could not produce the shapes; they depend on no pass ever writing a pointer VAR as a dest deref base, and no pass ever making LEA of an lval VAR. Worth an assertion or a test of `irop_is_lval` in fp_address_def.
- Item 6 for ops that define a second vreg through a hidden slot (UMAAL's accum slot holds both addends and the second result?): not looked at.
- The cache (item 11) trusts that every pass that mutates and returns 0 leaves the generation alone; not audited (it is the caller's rule).
- Static-chain, setjmp, inline asm: fp_build ignores them, dead_addrvar_elim does not check them (dse.c 700 and dead_lea_store.c 102 do). Nested functions cannot be judged (clang rejects them); setjmp program (h2.c) was UB-unclean.

## `fp_node`

- hash: df258998fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a TEMP/VAR vreg to its node index (TEMPs first, then VARs), or -1.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial).

**Tried.**  trivial.

**Open.**  nothing

## `ir_opt_frame_ptr_node`

- hash: 7533b5691e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Exported wrapper of fp_node.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial).

**Tried.**  trivial.

**Open.**  nothing

## `fp_defines`

- hash: 312e67be71
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when q's dest really (re)defines its vreg; STORE_INDEXED/POSTINC dests are bases, not definitions.

**Needs.**
1. Every op whose dest slot is a base rather than a definition is excluded here or by irop_dest_defines_vreg.
2. A dest that is a STORE through a pointer (lval) is not a definition.

**Checked by.**
1. line 51 names STORE_INDEXED/POSTINC.
2. line 51: irop_dest_defines_vreg (outside the group).

**Tried.**  Postinc/indexed ops with the dest as base were reasoned about only; p3/k used `*p++ = ..` in a loop (same).

**Open.**  A new op with a base-in-dest form would need adding to line 51.

## `fp_address_def`

- hash: 80d85020b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the VAR position whose address a LEA defines, -2 for an anonymous StackLoc address into a register, else -1.

**Needs.**
1. The dest is a real definition.
2. A non-lval LEA of a VAR is &VAR.
3. A LEA with an lval VAR src1 is really an address of that VAR (not the VAR's value).
4. Any op with a non-lval local src1 and no memory read yields an address-derived value.
5. A direct use of a StackLoc in src2 is ignored (anon objects are per dest temp only).

**Checked by.**
1. line 61 (fp_defines).
2. line 65.
3. NOTHING (lines 67-68 treat an lval LEA as &VAR; var_direct_read skips LEA src1 either way).
4. lines 69-70, ir_op_has MEM_READ.
5. NOTHING here; consumers dse.c/dead_lea_store.c do their own StackLoc marking.

**Tried.**  3: p4.c (&p->b, &*p, &(*p).a with a dead &p) - line 68 never ran: the frontend does not emit an lval LEA of a VAR in these shapes. 5: not tried (consumer-side).

**Open.**  Whether any pass produces `T <-- &*V` as an lval LEA; if so, a dead VAR holding a pointer could lose its assignment. Judged unreachable, not proven.

## `ir_opt_frame_ptr_copy_src`

- hash: 0635eb98d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the source node when q is a copy/pointer-arith (ASSIGN, LOAD, STORE, ADD, SUB src1) into a tracked node, else -1.

**Needs.**
1. Dest defines a tracked node and the op is not an address def.
2. Only src1 carries the address through ADD/SUB; src2 use must count as a read.
3. The source is a register value (not a deref).
4. A copy into an untracked node (PARAM) must not be a copy.

**Checked by.**
1. lines 76-88.
2. line 81-83 plus fp_build step 3 (k==2 is never skipped).
3. line 91.
4. line 88.

**Tried.**  p1.c f/g (param copied into pointer, address stored into P0: read, x kept), p3.c (joins, ADD in loops), p2.c (asm output redefining the VAR: dest recognised) - all same.

**Open.**  ADD with the address in src2 and SUB pointer difference are over/under-approximated only through reads; reasoned, not run.

## `fp_new_obj`

- hash: 308783673a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a zeroed IRFrameObj (growing the array) and returns its index.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial).

**Tried.**  trivial.

**Open.**  nothing

## `fp_obj_read`

- hash: 9c562502e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks an object read, or read_all for MANY; NONE is ignored.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial).

**Tried.**  trivial.

**Open.**  nothing

## `fp_join`

- hash: e44d83bf8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges one definition (obj, inexact flag) into a node; returns 1 when the node changed.

**Needs.**
1. Inexact is sticky and reported as a change.
2. NONE adds nothing; equal objs are a no-op.
3. Two different objects or an object and MANY become MANY, with every involved object flagged many.
4. Return value is 1 whenever a fact changed, for the fixpoint.

**Checked by.**
1. lines 123-127.
2. lines 128-134.
3. lines 137-142.
4. lines 126,133,143; 140 returns `changed`.

**Tried.**  p3.c g/h (two objects into one pointer, MANY): stores kept, results right.

**Open.**  nothing

## `ir_opt_frame_ptr_free`

- hash: ae69212b8b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all fact arrays and clears the cache fields; safe on NULL.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial).

**Tried.**  trivial.

**Open.**  nothing

## `ir_opt_frame_ptr`

- hash: d377de1623
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the cached facts if built in this pass generation with the same instruction count, else rebuilds.

**Needs.**
1. A cached result is valid only if no instruction changed since the build.
2. Outside the flat engine (generation 0) always rebuild.

**Checked by.**
1. line 326-327: generation and instruction count (a change within one pass call, e.g. dead_addrvar_elim NOPing, keeps old facts, which only stay conservative for that pass).
2. line 326 (opt_generation != 0).

**Tried.**  Not exercised across passes with in-place operand edits that keep n; the engine bumps the generation per plain pass call (pipeline_run.c:81).

**Open.**  A pass that edits operands in place without a change count could leave stale facts within one generation; not found.
