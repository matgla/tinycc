# source/backend/arch/arm/thumb/thumb-outline.c

## `tcc_gen_machine_outline_analyze`

- hash: 9c793fb736
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: fact

**Says.**  After the rehearsal pass of a function whose prologue saved LR it decides which runs of consecutive IR ops ("windows") the real
pass replaces by a BL into a shared out-of-line body: it fills plan_body/plan_end/plan_save for the real pass, enters this function's
windows into the global table (creating a body where an occurrence pays), and returns how many windows it planned.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. Every halfword of a window's bytes was produced by ot() in the rehearsal: no literal-pool word, no branch placeholder, no pad written
   straight into the section.
2. Every instruction of a window was emitted by the op it is scanned for: no later op's peephole rewrote it (the frame-word pair peephole
   turns a previous op's LDR/STR into the LDRD/STRD that also does the next op's access).
3. No instruction straddles a window's first byte or an op boundary inside it.
4. Every instruction of a window runs unchanged from a body at another address: no branch, no PC-relative access, no write to SP, no
   reference to LR or PC.
5. No window starts inside an IT block opened by an earlier op, and no window ends with an IT block still open (the body's BX LR must
   not be conditional).
6. No branch lands inside a window after its first op.  A branch to the first op is fine: the BL is written at that op's address.
   Labels reached only by `goto *p`, by `asm goto` or through a switch table count as branch targets too.
7. LR holds nothing that an op after the window still reads: an op that wrote LR must not be followed by a window before the caches
   that remember LR's value are reset.  (An op that reads LR can never be inside a window: 4 rejects it.)
8. A window's ops are of kinds whose code is position independent: no call, jump, return, inline asm, block copy, alloca.
9. A window is at least OUTLINE_MIN_BYTES and at most OUTLINE_MAX_OPS ops, and no two planned windows overlap.
10. A window may call a body that already exists only if its bytes and its relocations are exactly that body's (the table is keyed by a
    64-bit hash, so a collision must be caught).
11. Every relocation inside a window is re-emitted in the body with the same symbol and the same type; a relocation whose symbol has no
    ELF index disqualifies the op.
12. plan_save must be the number of bytes the real pass really sheds, because branch narrowing and CBZ fusion subtract it.
13. A function may reuse an earlier function's plan (identical code folding) only if it is static, not weak and not nested, and every
    replayed window is verified against this function's own captured bytes.
14. The real pass must generate a window's ops exactly as the rehearsal did, and must not flush the literal pool inside a window.
15. The returned count must equal the number of windows the real pass will call.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or NOTHING.

1. 783-788 and 792-797 (`cap.set`); the real pass repeats the test in thumb-outline.c: `outline_window_close`.
2. 802 (`cap.own[k] != i`).
3. 775-779 (`walk > a`), 813-816 (`x > b`).
4. 802 through thumb-outline.c: `outline_insn_ok` (191-311).  Two forms it lets through: a modified-immediate instruction with Rn = PC
   (270-278 rejects Rn = 14 only, so `ADD.W Rd, PC, #const` passes), and a pre-indexed SP writeback with U = 1 (295-296 rejects only
   U = 0, so `LDR.W Rt, [SP, #imm]!` passes).  Nothing found that makes the backend emit either.
5. 770 (`it_left == 0` at the start), 806-809 (the count), 815-816 (`it_left > 0` at the end), thumb-outline.c: `it_length`.
6. 883-884 in WINDOW_EXTEND and 836-837 in WINDOW_SIZE; 768 for the first op.  The sets come from the caller: gen/jump.c:44,
   gen/put.c:246 and gen/asm.c:81,154 set `is_jump_target`; codegen.c: `ir_codegen_fill_branch_targets` adds switch-table targets and
   sets every op to 255 under an IJUMP.
7. 768-770 (`lr_held`) through thumb-outline.c: `outline_insn_writes_lr` (319-347).  Doubtful in two places: the reset at a branch
   target is justified only by the imm_cache reset (codegen.c:5195-5200) and no other cache was checked; and 321-328 answers 0 for a
   16-bit `POP {lr}` (a 16-bit `LDR Rt,[pc,#imm]` cannot name LR at all, Rt is three bits).
8. 770 through thumb-outline.c: `outline_op_kind_ok` (365-379).
9. 880 and 892-895 (OUTLINE_MAX_OPS), 909 (OUTLINE_MIN_BYTES), 904 + 887-888 + 932-933 (`taken`).
10. 919-920 (`body_matches`), and 860 for the replayed windows.
11. 817-823 (`rel_esym <= 0` disqualifies, the hash mixes symbol and offset) and thumb-outline.c: `body_create` (641-657).  Only
    R_ARM_GOT_SBREL12 relocations are ever captured (arm-thumb-emit.c:2088), so no other type can be dropped.
12. 930 (`s - 4`) and 868 (`2 * nhw - 4`), consumed by arm-thumb-call.c: `rehearsal_max_shrink_between`.  NOTHING for the case of a
    window that falls back in the real pass: plan_save then promises bytes that are not shed.
13. 848-850 (`foldable`), 858 (`end <= n`), 860 (`body_matches` per window).
14. NOTHING in this function.  The real pass compares and falls back (thumb-outline.c: `outline_window_close`), or stops the compile
    with "internal error: outlined window at 0x%x was not all emitted through ot()".
15. 869 and 931 (`planned++`).  `plan_add` returns without recording when `bisect_ok()` refuses (716-719), so with TCC_OUTLINE_LIMIT
    set the count is larger than the number of windows planned.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- No program was judged "hit".  All 28 programs in out/ were judged and are "same": t3.c was first judged "unclean" for a signed
  overflow of my own, and t1.c, t2.c and t3.c were rewritten with unsigned arithmetic before they were judged.
- 12. and 14.: out/t1.c, out/t2.c and out/t3.c put 36 functions of 1-1.5 KB with 80-130 literal-pool entries and up to four outlined
  windows each, sweeping the filler length by one op, to move a real-pass pool flush into a window: 35 outlined calls, 0 fallbacks, no
  internal error, "same".  The judge flags (-fno-pic -mno-sb-relative-got) also switch off the relocation path, so 11 could not be
  reached at all.
- 7.: out/m4.c: eight functions with 14 live locals, an if/else join and global reads in both arms.  The backend does park values in
  LR there (`sub.w lr, r7, #7`, `ldr.w lr, [pc, #80]`, `ldr.w r0, [lr, #4]`) and the join resets lr_held; 12 windows were outlined
  and the judge says "same".  Every LR write I saw is read by the next op or the one after, so no window fits between them.
- 4. (the two forms): out/s1.c-s8.c, out/m1.c-m5.c, out/t1.c-t3.c cover the ALU, load/store, SP-relative, 32-bit and 64-bit forms the
  backend emits at -Os; none produced a PC- or SP-dependent instruction inside a window.
- 13.: out/m1.c (two non-static seeds, then three identical static twins): 121 of 141 lines ran, the replay path included, "same".
- 1., 2., 3., 5., 6., 8., 9., 10.: out/s1.c, out/s4.c, out/s6.c, out/m1.c-m5.c, out/t3.c, 95-121 of 141 lines each, "same".
- 6. with a computed goto: out/p3.c (three functions with `goto *p` over an if/else): 769 ran on every op, as
  codegen.c: `ir_codegen_fill_branch_targets` fills the whole map under an IJUMP, and only single-op windows were planned; "same".
- 6. with a switch: out/s7.c (four case labels over a 4-way switch): 769 ran on the case targets, which
  codegen.c: `ir_codegen_fill_branch_targets` takes from the switch tables; "same".
- 6. and 8. with ternaries: out/p4.c, 94 of 141 lines, "same".
- 8. with a loop, a call in the middle, an array and two calls: out/s2.c, out/s3.c, out/s5.c, out/s8.c, 63-77 of 141 lines, "same".
- 15.: out/p1.c, out/pr1.c-pr4.c, out/q1.c-q4.c (functions whose prologue does not save LR, so analyze runs on main only): "same".

**Open.**  What was not looked at or is not clear; or nothing.

- Never ran in any judged program: 746-747 (statistics), 777-778 (an instruction straddling two ops), 794-797 (a 32-bit instruction
  whose second halfword is unset), 807 (an IT block), 820-822 (a relocation inside a window), 920 (a hash collision).
- 807: no program made the backend emit an IT block at -Os with these flags; the IT accounting is read, not attacked.
- 777-778: the frame-word pair peephole did not fire in out/m3.c or out/m5.c (volatile array, address-taken array, address-taken
  64-bit locals, struct fields); the guard is read, not attacked.
- 11.: only reachable with pic and sb-relative GOT, which the judge switches off.
- 12. and 14. need a real-pass fallback or a pool flush inside a window; the sweep did not produce one, so neither the CBZ/narrowing
  promise nor the "not all emitted through ot()" stop is exercised.
- 15. needs TCC_OUTLINE_LIMIT, which the judge does not set; read only.
- The judge could not build its libtcc1 archive (read-only tree, compiler binary rebuilt during the session) until
  MAKEFLAGS=LIBTCC1_BM_DIR=/tmp/libtcc1-bm-cbee140b5149/ was set in its environment.
- Not reviewed: nothing in 741-979 was skipped; the helpers outline_insn_ok (191-311) and outline_insn_writes_lr (319-347) were
  decoded by hand for every form the backend emitted in the disassembly of the programs above.

## `memo_find`

- hash: 857d5bca70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Open-addressing lookup of a 64-bit function-fingerprint key (0 mapped to 1) in the memo table; with insert it adds a zeroed entry, growing and rehashing at 75% load; without insert returns NULL when absent.

**Needs.**  1. Table size is a power of two so `& m` is a valid index (cap 1024 doubled).
2. A free slot always exists so the probe loop ends (load < 75% enforced before insert; lookup-only never inserts).
3. The returned pointer is not used across a later insert (a rehash frees the old array).
4. Rehash re-inserts every live entry exactly once (recursive call sees cap doubled, so no nested growth).

**Checked by.**  1: lines 520, 530 (cap starts 1024, doubles).
2: line 516 grows before insert; 528 guards cap 0.
3: caller (thumb-outline.c ~line 847-971) takes fm after the last memo_find and calls only memo_push before using it; memo_push does not touch memo.
4: lines 518-526; memo_n reset at 522, key 0 never stored (514).

**Tried.**  t5.c ran 21 of 25 lines (lookup miss, insert, hit for the static twin); no growth past 1024 (524-525). Verifier (opus): t1-t3 never reached the planner because their functions are leaves (the -Os outliner only captures bodies whose prologue saved LR, codegen.c:5005); t4.c (non-leaf copies) and t5.c (static non-leaf copies, so ICF memo applies) reach it, same at all levels.

**Open.**  A 64-bit key collision between two different functions is not detected here; the twin path re-verifies windows with body_matches, so only a failed match falls back. A colliding key was not tried (t5.c only ran the normal miss/insert/hit path).

## `memo_push`

- hash: 13c3dc3e88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an int to the growable memo_plan array.

**Needs.**  1. memo_plan_n < memo_plan_cap after growth; realloc result non-NULL.

**Checked by.**  1: lines 546-550 (tcc_realloc aborts on failure).

**Tried.**  t5.c ran 6 of 6 lines.

**Open.**  Offsets stored in memo_find entries are uint32 `first`; no overflow concern at realistic sizes.

## `plan_clear`

- hash: ad78296194
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the three per-function plan arrays and resets plan_n.

**Needs.**  1. No later reader uses plan_* after clearing (readers test plan_body for NULL).

**Checked by.**  1: line 559 NULLs the pointers; op_start tests plan_body (line 1102).

**Tried.**  t1-t5 ran 7 of 7 lines.

**Open.**  nothing

## `tcc_gen_machine_outline_reset`

- hash: 8fc54c4953
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all per-TU outliner state at the end of a translation unit.

**Needs.**  1. Every owned buffer is freed and its pointer/count zeroed so a second TU starts clean.
2. sup.active is cleared so no window survives.

**Checked by.**  1: lines 566-599 cover tab, bodies, body_hw, body_rel_*, memo, memo_plan, plan, sup, cap (memset zeroes struct).
2: memset(&sup,0) line 593.

**Tried.**  t4.c/t5.c ran 36 of 36 lines.

**Open.**  bisect_ok's static counter and lim are deliberately not per-TU (debug only). Static stats counters not reset (not read here).

## `body_matches`

- hash: adfeb3a149
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether the captured bytes [a,b) and their relocations equal body `bi` (halfwords and the sequence of (offset, ELF symbol) relocs); guards against a hash collision.

**Needs.**  1. Compared length equals bd->nhw, bytes equal, relocs in range equal pairwise and in count.
2. cap.hw covers [a,b) (cap.set set) - memcmp reads cap.hw + k0 for nhw halfwords.

**Checked by.**  1: lines 672, 680, 684.
2: callers only pass windows whose ops were checked ok[] (all bytes set, line 782-796 in the planner).

**Tried.**  t4.c/t5.c ran 7 of 14 lines; mismatch exits (673, 677-682) not reached.

**Open.**  The memcmp happens after the length check so it never reads beyond bd->nhw; relocs with esym -1 are excluded by the planner (good=0 at 'rel_esym <= 0').

## `it_length`

- hash: 18141e5179
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of instructions an IT instruction with first halfword h makes conditional, or 0 when h is no IT.

**Needs.**  1. Only call for the first halfword of an instruction.

**Checked by.**  1: caller line 809 passes h1 only; a 32-bit instruction's first halfword is >=0xE800 so never 0xBFxx.

**Tried.**  t4.c/t5.c ran 3 of 7 lines; no IT instruction inside a window (692-695).

**Open.**  nothing

## `bisect_ok`

- hash: 7ccc73ad38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Debug gate: true unless TCC_OUTLINE_LIMIT=N and N windows were already admitted.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  t4.c/t5.c ran 5 of 10 lines (707-713 not reached).

**Open.**  nothing

## `plan_add`

- hash: 1ecfc041b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a planned window at op k (end op, body, saving) in the per-function plan arrays, allocating them on first use, subject to bisect_ok.

**Needs.**  1. k is in [0,n) and n is the same for the whole function.
2. Arrays zero/-1 initialised so unplanned ops have plan_body -1.
3. st_saved accounting is advisory only.

**Checked by.**  1: callers loop k<n (lines 857-868, 905); plan_n set once under `!plan_body` (722).
2: lines 724-727 (malloc then -1 fill; end/save zeroed).
3: statistics only.

**Tried.**  t4.c/t5.c ran 14 of 15 lines.

**Open.**  If bisect_ok vetoes the first window plan_body stays NULL; memo recording at line 965 then guards with `&& plan_body`.

## `tcc_gen_machine_outline_suppressing`

- hash: 955b10b971
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether a recorded window is open.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  t1-t5 ran 2 of 2 lines.

**Open.**  nothing

## `sup_reloc`

- hash: 1ef77b6aa9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records a GOT_SBREL12 relocation (offset relative to window start, ELF symbol index or -1) of the open window.

**Needs.**  1. sym->c is a registered ELF symbol so that the key equals the rehearsal's.
2. sup.vbase is already set (window active).

**Checked by.**  1: caller arm-thumb-emit.c ~2060-2065 registers sym via put_extern_sym before reaching the reloc; and sym==NULL cannot reach the reloc branch (`if (sym && ...)`).
2: capture_reloc calls sup_reloc only when sup.active (line 170).

**Tried.**  none: t5.c put a global read in the repeated code but no relocation was recorded inside a window. Rework 2026-12-10: the only caller chain is arm-thumb-emit.c:2088 (inside `if (sym && pic && text_and_data_separation && sb_relative_got && r1 == PREG_NONE)`, line 2077) -> tcc_gen_machine_outline_capture_reloc (thumb-outline.c:171) -> sup_reloc; every judged ARM build passes -fno-pic -mno-sb-relative-got (tests/ir_tests/qemu/mps2-an505/Makefile:133), which clears all three (libtcc.c:5050-5054); `// flags: -fpic` sets only pic back (libtcc.c:5041-5044) and -m flags are not program options.

**Open.**  unreachable: only the R9 SB-relative GOT load of YasOS PIC code calls it (arm-thumb-emit.c:2077-2088), and PIC with the YasOS loader is refused by design (the QEMU harness has no GOT base in R9; x86_64-tcc has no Thumb backend). A Sym with c<=0 would give -1, which never equals a rehearsal key >0 in body_matches, so it errs toward fallback.

## `tcc_gen_machine_outline_suppress`

- hash: d90801f3f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Inside an open window records the instruction's halfwords into sup.hw/sup.set instead of writing it; returns 1 so ot() skips the write.

**Needs.**  1. Instruction size is 2 or 4 and its address is not before the window start.
2. The buffer holds k+2 halfwords before storing.
3. Instructions written by paths other than ot() are detected later (all_set).

**Checked by.**  1: line 1009-1010 tcc_error.
2: lines 1011-1020 (grows to >= k+2, new part zeroed).
3: outline_window_close lines 1047-1049, 1080-1081.

**Tried.**  t4.c/t5.c ran 19 of 21 lines (not 1010, 1015).

**Open.**  Relocations other than GOT_SBREL12 inside a window (the planner admits only ops without them via outline_op_kind_ok) not looked at here.

## `outline_window_close`

- hash: 24c855a53c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Ends the open window: if the recorded bytes and relocs equal the body, rewinds ind and emits the BL; otherwise writes the recorded halfwords and relocations back where generated.

**Needs.**  1. Every halfword of [vbase, ind) was recorded (all_set).
2. Recorded bytes and relocs equal the body exactly, else fallback.
3. Fallback restores the byte-identical code and the GOT_SBREL12 relocs.
4. code_size and the frame/spill caches are fixed when ind is rewound.
5. The window ends at an op boundary before the next op's address is recorded.

**Checked by.**  1: lines 1047-1049, 1080-1081.
2: lines 1050-1061.
3: lines 1083-1088 (relocs with esym>0 only; sup_reloc yields -1 only for unregistered, which the planner rejected).
4: tcc_gen_machine_outline_window_closed (arm-thumb-frame.c 211-218).
5: codegen.c 5116 calls op_end before taking the address; function_end closes the last window.

**Tried.**  t4.c/t5.c ran 17 of 41 lines; the reloc copy (1069-1088) and 1054-1059 not reached.

**Open.**  Fallback emits raw halfwords through o(), skipping literal-pool span checks that ot() would do; ot() already counted them, so only a pool-range overrun inside a fallen-back window could matter. Not tested: judge never ran the outliner.

## `tcc_gen_machine_outline_op_end`

- hash: 95e224ed32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Closes the open window when the real pass reaches op i at or past the window's end op.

**Needs.**  1. Called for every op, before op i's address is taken.

**Checked by.**  1: codegen.c 5116-5118, 7317-7319 (callers); condition `i >= sup.end_op` tolerates skipped indices.

**Tried.**  t4.c/t5.c ran 4 of 4 lines.

**Open.**  nothing

## `tcc_gen_machine_outline_op_start`

- hash: f3e01a6113
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Opens a planned window at op i: sets body/end, clears the recorded set, resets frame pairing and records ind as the window base.

**Needs.**  1. A previous window was closed (op_end runs first for the same i).
2. i indexes a planned op.
3. Window start address equals ind when the op's address is recorded.

**Checked by.**  1: line 1102 returns when sup.active (a still-open window just continues).
2: line 1102 (plan_body, i<plan_n, plan_body[i]>=0).
3: codegen.c 5209-5210 calls it right after recording op i's address.

**Tried.**  t4.c/t5.c ran 11 of 11 lines.

**Open.**  If op_end was skipped for a window end exactly equal to the next window's start, the new window would be ignored silently and the old one extended; relies on codegen calling op_end(i) first for every i.

## `tcc_gen_machine_outline_function_end`

- hash: f9503e7ea1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Closes any still-open window at the end of a function's real pass and clears the plan.

**Needs.**  1. Window left open by the last ops is closed before the epilogue's address is used.
2. Plan freed so the next function starts clean.

**Checked by.**  1: line 1117.
2: line 1118.

**Tried.**  t4.c/t5.c ran 4 of 4 lines.

**Open.**  Error paths (tcc_error longjmp) skip it; the plan then leaks until reset, which frees it.

## `outline_stats_on`

- hash: dfc4264785
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the cached TCC_OUTLINE_STATS level (0 if unset).

**Needs.**  1. none beyond the types

**Checked by.**  none

**Tried.**  p1, p2: ran (5 of 5)

**Open.**  nothing

## `tcc_gen_machine_outline_enabled`

- hash: 9eb76d8b48
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns whether this compile outlines: -Os, optimize>0, TCC_NO_OUTLINE unset, and not check-only, debug, coverage or backtrace.

**Needs.**  1. every mode that makes one function's code run from another's is excluded (debug, coverage, backtrace)

**Checked by.**  1. line 107-108 lists those; -fsanitize / stack-protector are not excluded (they add code only, not shared bodies of the ops allowed)

**Tried.**  p1 (-Os, -minline-atomics) and p2 (verifier) ran all 6 lines: same

**Open.**  whether instrumentation flags other than -g/-b/coverage matter

## `tcc_gen_machine_outline_capture_begin`

- hash: f94824e3bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Starts a capture: records base = ind, resets reloc count and the set-map.

**Needs.**  1. called only before a pass whose ot() calls follow at ind >= base
2. set[] zeroed over the whole allocated range

**Checked by.**  1. codegen.c: caller (5008) right before the rehearsal
2. line 116-117 memset over cap.cap

**Tried.**  p1, p2: ran (7 of 7)

**Open.**  nothing

## `tcc_gen_machine_outline_capture_end`

- hash: 3da53837c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stops capturing.

**Needs.**  1. none beyond the types

**Checked by.**  none

**Tried.**  p1, p2: ran (3 of 3)

**Open.**  nothing

## `cap_reserve`

- hash: 4796ba07e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows hw/set/own so n halfwords fit, zeroing the new part of set.

**Needs.**  1. nc >= n
2. new set bytes zero
3. realloc of all three arrays agree on nc

**Checked by.**  1. line 130-131
2. line 135
3. lines 132-134, 136

**Tried.**  p1 (10 of 11 lines; the growth loop at 131 never ran: 4096 halfwords were enough)

**Open.**  growth beyond 4096 halfwords (8 KB function) not exercised

## `tcc_gen_machine_outline_capture`

- hash: 6b4e2f0a89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records an instruction's halfwords, set flag and owning IR op at (at-base)/2.

**Needs.**  1. at-base even and >= 0
2. arrays have room for k+2
3. own op is the op that emitted the instruction (the analyzer checks cap.own)
4. size 2 or 4 only

**Checked by.**  1. line 143 / ot() alignment
2. line 146
3. line 147 (codegen_instruction_idx at ot time; analyzer line 802 compares)
4. line 143

**Tried.**  p1: all 14 lines ran, output agrees

**Open.**  a later rewrite of captured halfwords (peephole rewind, branch patch) is not seen here; left to the analyzer's set/own checks

## `tcc_gen_machine_outline_capture_reloc`

- hash: f5e741a806
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Forwards a GOT reloc to the suppress list and records it (offset from base, ELF symbol index) in the capture.

**Needs.**  1. at >= cap.base
2. symbol has an ELF index when recorded (else -1)
3. arrays grow

**Checked by.**  1. NOTHING (callers pass ind - size)
2. lines 180-183 (but put_extern_sym may return early under nocode_wanted/check_only, leaving -1)
3. lines 174-179

**Tried.**  none: its only caller (arm-thumb-emit.c:2078-2088) needs pic + text/data separation + -msb-relative-got, and the judge builds with -fno-pic -mno-sb-relative-got (a `// flags:` line refuses -m options); no judged program can reach it

**Open.**  unreachable: its only caller is the SB-relative GOT load in arm-thumb-emit.c:2077-2088, under `pic && text_and_data_separation && sb_relative_got` (copied from TCCState at arm-thumb-gen.c:3478-3480). The judge builds with -fno-pic -mno-sb-relative-got (tests/ir_tests/qemu/mps2-an505/Makefile:133), -fno-pic clears all three (libtcc.c:5050-5054), and `// flags:` takes no -m option (review_pipeline.py FLAG_OK); the R9-based GOT is the YasOS loader's PIC model, which the bare-metal judge refuses by design. Rework attempt (claude-opus-5-5, 2026-12-10): `#pragma comment(option, "-fpic"/"-mpic-data-is-text-relative"/"-msb-relative-got")`, and even the same flags on the armv8m-tcc command line at -Os, gave an object with no R_ARM_GOT_SBREL12 relocation for extern globals (the bare-metal target never takes the GOT32 path). If ever judged: the -1 index path with nocode_wanted, GOT-using windows.

## `outline_insn_writes_lr`

- hash: 9a3fed208e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns whether the instruction may write LR; fallback treats any LR field as a write.

**Needs.**  1. every instruction that writes LR returns 1 (else a BL follows a cached LR scratch)
2. false positives are only a lost window

**Checked by.**  1. 16-bit: only ADD/MOV high can write LR. 32-bit: loads (f1/LDM list bit 14), data-processing Rd f2, multiply f1/f2, rest by fallback. Stores return 0 (line 334): a STREX status Rd or a writeback base equal to LR is not seen
2. by design

**Tried.**  p1: -Os -minline-atomics with windows after exchange/fetch_add/CAS/fetch_or in 4 functions: same. STREX status in LR could be picked from scratch quad (arm-thumb-call.c:2573) but atomics are not window ops and no LR cache is known to survive them

**Open.**  STREX/STREXB/STREXH Rd (bits 11:8 / 3:0) and STM/LDR writeback to LR unproven safe; needs a window reading LR-cached scratch right after an atomic loop

## `outline_body_pays`

- hash: f240bf79c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns whether seen occurrences of s-byte windows justify creating the shared body.

**Needs.**  1. only a policy: any answer is correct code

**Checked by.**  1. none needed

**Tried.**  p2 (verifier): six non-leaf functions sharing one ALU chain at -Os (TCC_OUTLINE_STATS: 5 bodies, 13 calls); 2 of 2 lines ran, same

**Open.**  overflow impossible for realistic sizes

## `outline_op_kind_ok`

- hash: 134dc0a995
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns whether an IR op kind may start a window (a fixed list of ALU/memory ops).

**Needs.**  1. ops listed emit no branches, calls, or LR/SP writes beyond what outline_insn_ok vets per instruction

**Checked by.**  1. outline_insn_ok (per-halfword check in analyze, line 802) is the real guard; the list is only a filter

**Tried.**  p1, p2: ran (6 of 6), same

**Open.**  LOAD/STORE with volatile or a LEA of a local not tried; the per-instruction check covers them

## `fnv_mix`

- hash: 6f27f7c98a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Mixes 8 bytes of v into FNV-1a hash h.

**Needs.**  1. none beyond the types

**Checked by.**  none

**Tried.**  p1, p2: ran (5 of 5)

**Open.**  nothing

## `tab_alloc`

- hash: b4765b21ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates cap/TAB_PAGE zeroed pages.

**Needs.**  1. cap is a multiple of TAB_PAGE
2. allocations succeed (tcc_malloc aborts)

**Checked by.**  1. tab_find: cap starts at TAB_PAGE and doubles
2. libtcc.c: tcc_malloc

**Tried.**  p1, p2: ran (6 of 6)

**Open.**  nothing

## `tab_release`

- hash: 28b98f34c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees all pages and the page array.

**Needs.**  1. cap equals the cap used for alloc

**Checked by.**  1. tab_find passes oc = old tab_cap

**Tried.**  p1: ran (5 of 5)

**Open.**  nothing

## `tab_find`

- hash: 57be3e1a99
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Open-addressing lookup of a window key, inserting a zero word if asked; rehashes at 75% load.

**Needs.**  1. key 0 maps to 1 (key 0 marks an empty slot)
2. table never full, so probe terminates
3. rehash keeps every entry and its value
4. a returned pointer stays valid until the next insert
5. collision of two windows is harmless

**Checked by.**  1. line 452-453
2. lines 454, 458 (doubling at 75%)
3. lines 461-463 (reinsert, tab_n recomputed)
4. NOTHING (callers must not hold it across insert)
5. NOTHING here; analyzer compares code with the body at the window's end (header comment)

**Tried.**  p1: 20 of 25 lines ran; rehash (462-465) not reached: needs more than 3/4 of TAB_PAGE distinct windows

**Open.**  rehash path and a held pointer across an insert in the caller (line 908 region) not examined

## `outline_stats_report`

- hash: 3b5bdd1a05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Prints the outline counters to stderr at exit.

**Needs.**  1. none beyond the types

**Checked by.**  none

**Tried.**  none: registered only when TCC_OUTLINE_STATS is set in the compiler environment (line 744); no judged program can reach it

**Open.**  unreachable: registered by atexit only when outline_stats_on() (thumb-outline.c:87-96) reads TCC_OUTLINE_STATS from the compiler's environment (caller tcc_gen_machine_outline_analyze, thumb-outline.c:744-747); an environment variable of the compiler is refused by the judge by design, and it only prints statistics (debug tracing).

## `body_create`

- hash: b3b6097e1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Copies the captured halfwords [a, b) of the current function into a new shared body (the cap-side table `body_hw`, the relocation table, and a `BX LR`-terminated copy in `.text.tcc_outlined` with a local Thumb STT_FUNC symbol), re-emitting each captured GOT_SBREL12 relocation inside the range, and returns the body index.

**Needs.**
1. The section and tables are sized before use: `outline_sec` exists with flags of .text and align >= 4; `bodies`, `body_hw`, `body_rel_*` have room.
2. `nhw` fits `OutlineBody.nhw` (uint16) and `2*nhw+2` fits the section add; `a`, `b` are 2-aligned, inside the captured area, and every halfword in [a,b) was captured (cap.set).
3. The emitted bytes are the captured halfwords little-endian, followed by `BX LR` (0x4770).
4. The relocations kept are exactly those whose offset lies in [a, b), in capture order, with offsets relative to the body start and the ELF symbol index of the target (never -1), recorded in the table in the same order `body_matches` walks them.
5. The relocation offset in the section equals the body's section offset plus the in-body offset (so it hits the instruction start, as greloc does in .text).
6. The symbol value carries bit 0 (Thumb), size covers code + BX LR, and the name is unique per body.
7. The body's code has no PC-relative/branch/SP/LR use, and is position independent apart from its relocations (a property of the window chosen by the caller).
8. `outline_sec` and the tables are reset per translation unit, so a stale Section pointer is never used.

**Checked by.**
1. 607-624 (create-on-first-use, doubling growth of bodies/body_hw); 609-612 sh_flags and align; body_rel growth 646-651.
2. nhw <= 12 ops: thumb-outline.c: tcc_gen_machine_outline_analyze (OUTLINE_MAX_OPS, WINDOW_EXTEND); halfword capture set: analyze 782-806 (`cap.set[k]`, instruction straddle checks) before body_create is reached. Not checked in body_create itself.
3. 634-640.
4. 643-645 (range), 652-655 (table), relocation order: capture order from tcc_gen_machine_outline_capture_reloc (182-184) and `cap.rel_esym[r] <= 0` rejects the window at analyze 820; matching side body_matches 675-686.
5. 656 (`off` taken before section_ptr_add at 632-633, `ro` relative to a).
6. 661-662 (off+1, 2*nhw+2), 659-660 (name by nbodies).
7. NOTHING in body_create: thumb-outline.c: outline_insn_ok (analyze 797) decides it; not part of this function.
8. 576-581 (reset of the tables and `outline_sec = NULL`) in the TU-end function; not re-verified by a two-TU program.

**Tried.**
- 7: programs h1/h3/k1/k2 (pure ALU, byte load/store, 64-bit accumulate, global loads, 5-6 functions repeating 4-6 windows, forward branch + call so the rehearsal pass runs): 4 bodies, 20 calls at -Os, judge "same" at every level. h1 and k1 also exercise stores and LDRB/STRB in bodies.
- 4/5: the GOT_SBREL12 loop (lines 643-656) is only reached with -fpic -mno-pic-data-is-text-relative, which the judge's flag filter and fixed -mno-sb-relative-got do not allow, so it never ran under the judge. Compiling out/h1.c by hand with those flags showed 5 relocations in .rel.text.tcc_outlined at offsets 0, 0x20, 0x46, 0x4e, 0x54 against arr/g1/g2 (plausible instruction starts), but the object was not linked or run.
- Note for anyone repeating this: outlining only runs for functions that save LR, optimize>0 with -Os, and take the dry/rehearsal passes (a forward branch or many dirty registers); straight-line functions never reach the outliner (no `[OUTLINE]` stats line).

**Open.**
- Lines 643-656 (relocations) not run under the judge; only inspected on a hand-built object.
- 8 (per-TU reset) not tested with several TUs; a body index surviving a TU boundary was not tried.
- Condition 7 and the choice of windows belong to the caller and were not reviewed.
- No new bug found; the function is small and I judge the code right, but the coverage is 32/45 lines.

## `outline_insn_ok`

- hash: 1e72866a95
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when the Thumb instruction `(h1, h2, size)` can safely execute inside a `-Os` outlined body called via `BL` (no branches, no PC-relative reads, no SP writes, no references to `LR` or `PC`).

**Needs.**
1. Every 16-bit instruction accepted (`size == 2`) has no branch, no PC-relative access, no write to SP, and no reference to LR or PC.
2. In `0xE800` (load/store dual/exclusive/multiple, lines 237-255), `TBB`/`TBH`/`LDREX`/`STREX` and `SRS`/`RFE` are rejected, `SP`/`LR`/`PC` are excluded from register lists and dual data registers, and `SP` writeback is rejected.
3. In `0xEA00` (data processing shifted reg, lines 256-264), `0xF000` (modified/plain binary imm and branches, lines 265-287), and `0xFA00` (data processing reg, lines 299-305), branches/misc control (`h2 & 0x8000`) are rejected, `SP`/`LR`/`PC` are rejected where encoded, and `rn == 15` is only reached for encodings where `Rn=15` ignores `PC` (`MOV`/`MVN`/`BFC`/`SXTH`/`UXTH`/`SXTB`/`UXTB`).
4. In `0xF800`/`0xF900` (load/store single, lines 288-298), `rn` is not `LR`/`PC`, `rt` is not `SP`/`LR`/`PC`, pre/post-indexed writeback on `SP` is rejected, and any register-offset index `Rm = h2 & 15` (`!(h1 & 0x0080) && !(h2 & 0x0800)`) is not `SP`/`LR`/`PC`.
5. In `0xFB00` (multiply/divide, lines 306-310), `rn`, `rd`, `rm` are not `SP`/`LR`/`PC` and `ra` is `15` (unused) or `< 13`.
6. Unknown/coprocessor/FP instructions are rejected.

**Checked by.**
1. `thumb-outline.c:197-233` (rejects `BX/BLX` at 207, `LDR` lit at 212, `ADR` at 220, hints except `NOP`/`IT` at 228-229, and `SP` adjust/`CBZ`/`PUSH`/`POP`/`B`/`SVC`/`UDF` at 232; allows `SP`-base read-only `LDR`/`STR`/`ADD` at 218, 222).
2. `thumb-outline.c:237-255` (`!p && !w` rejects exclusive/table branch at 242; checks `rn == 15 || rn == 14`, `rt`/`rt2 >= 13`, `rn == 13 && w` at 245-247; checks `op == 1 || op == 2`, `rn >= 13`, `h2 & 0xE000` at 249-253).
3. `thumb-outline.c:256-287,299-305` — **partial**: `h2 & 0x8000` rejected at 267; `rd == 15` allowed only when `s == 1` (`TST/TEQ/CMP/CMN`) at 261, 275; `ADR` (`op == 0x00, 0x0A`) and `rn == 15 && op != 0x16` rejected at 282, 284; **NOTHING** checks the `op` bits when `rn == 15` in `0xEA00` (259), `0xF000` modified imm (273), or `0xFA00` (304) (relies on backend never emitting non-MOV/MVN/BFC/extend ops with `rn == 15`).
4. `thumb-outline.c:288-298` checks `rn`, `rt`, and `SP` writeback; **NOTHING** checks `Rm = h2 & 15` for register-offset `LDR.W`/`STR.W` (`!(h1 & 0x0080) && !(h2 & 0x0800)`) against `R_IS_SP_LR_PC(rm)` (indirectly protected only because `tccls.c` does not allocate `LR` and `lr_held` in `tcc_gen_machine_outline_analyze` blocks ops after `outline_insn_writes_lr`).
5. `thumb-outline.c:306-310`.
6. `thumb-outline.c:311` (`return 0;`).

**Tried.**  `out/outline_1.c` (`same`, 37 of 92 lines ran; 1 body, 3 calls), `out/outline_cases.c` (`same`, 52 of 92 lines ran), `out/outline_more.c` (`same`, 43 of 92 lines ran), `out/outline_ldr_lr.c` (`same`, 42 of 92 lines ran; 1 body, 3 calls).

**Open.**  Whether any backend path can leave `R_LR` live into a `LDR.W`/`STR.W [Rn, LR]` without `outline_insn_writes_lr` setting `lr_held` (note `outline_insn_writes_lr` does not mark `BL`/`BLX` if `BL` encoding lacks nibble `0xE`), and uncovered `0xE800`/`0xF000` `ADR`/`SBFX`/`UBFX` branches in `outline_insn_ok`.

## `tcc_gen_machine_outline_shrink_between`

- hash: 3fa1cfefe2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns an upper bound on the bytes shed in the real pass, relative to the rehearsal, by `-Os` outlined windows starting strictly between IR indices `from_ir` and `to_ir`.

**Needs.**
1. `plan_body` / `plan_save` are already populated for the current function before the real pass checks `cbz_forward_ok_biased`.
2. Every outlined window that can reduce the byte distance from `from_ir` to `to_ir` starts at an index `k` with `from_ir < k < to_ir` and `k < plan_n` (i.e., no window starts at `<= from_ir` and ends inside `(from_ir, to_ir]`, nor starts inside `(from_ir, to_ir)` and ends past `to_ir` unless its full `plan_save[k]` is counted).
3. `plan_save[k]` is an upper bound on the bytes saved by window `k` between the rehearsal and the real pass.

**Checked by.**
1. `source/ir/codegen.c:7419` (`tcc_gen_machine_outline_analyze` populates `plan_*` at end of rehearsal before the real pass); line 1125 handles `!plan_body` (`return 0`).
2. `arm-thumb-call.c:3791-3797` (`cbz_forward_ok_biased` passes `from_ir = jump_ir` (`TCCIR_OP_JUMPIF`) and `to_ir = target_ir` (branch target or `next_instruction_index`); `outline_op_kind_ok` at `thumb-outline.c:365-379` rejects `JUMPIF` so no window spans `from_ir`, and `WINDOW_SIZE`/`WINDOW_EXTEND` at `thumb-outline.c:836,883` stop before `is_jump_target`).
3. `thumb-outline.c:868,930` (`plan_save[k] = s - 4 = 2 * nhw - 4`, and fallback in `outline_window_close` at lines 1082-1088 emits the full `s` bytes).

**Tried.**  `out/outline_shrink2.c` (`same`, 8 of 8 lines ran; `TCC_OUTLINE_STATS=2` shows 1 body, 5 calls, 170 bytes saved).

**Open.**  Nothing.
