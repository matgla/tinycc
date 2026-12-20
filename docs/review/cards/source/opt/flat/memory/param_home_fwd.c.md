# source/opt/flat/memory/param_home_fwd.c

## `tcc_ir_opt_param_home_fwd`

- hash: f3fd575f85
- status: draft
- report: param-home-fwd-ignores-derived-pointer-store.md, param-home-fwd-ignores-static-chain.md
- by: Kimi (exact model version unavailable), 2026-12-03; updated by Antigravity, 2026-12-18
- kind: rewrites

**Says.** A word of a by-value parameter that still has its incoming value can be read as the incoming PARAM (or the TEMP loaded from the incoming stack word), and its entry home store can go when no other read needs the home.

**Needs.**

1. The candidate home store runs unconditionally before every use that is rewritten.
2. The saved operand is the value stored at entry and is never redefined into another value before a rewritten use.
3. A forwarded read observes exactly the stored four bytes, with no volatile access, trapping access or extension change.
4. Every direct access overlapping the home is seen: every write rejects the home, and every read is either forwarded or keeps the entry store.
5. Every address through which another instruction can read or write the home also rejects it, including pointers derived from another offset in the same object.
6. Dropping the entry store is allowed only when no unforwarded read remains; keeping a home because of a partial or non-word read must not discard that read's bytes.
7. Inline asm, label addresses and returns-twice calls cannot introduce an unobserved change or a second entry into the region.
8. The home limit and the call/register-pressure budget may only decline a rewrite, never make an accepted rewrite wrong.
9. The scans' instruction indices and operand facts remain valid while all selected homes are rewritten.
10. No other function reads or writes the home through the static chain.
11. The width taken for an aggregate operand covers every home the operand overlaps.
12. A saved PARAM is not written through its own address (`&p`).

**Checked by.**

1. Candidates are collected only before the first non-entry jump target or control-flow instruction (1678-1685); collection is a straight prefix of the function entry.
2. Only a PARAM or a TEMP whose nearest earlier definition is an accepted incoming stack-word LOAD is saved (1693-1706, `phf_stack_word_load` at 1642-1655). Other PARAM/TEMP destination writes mark the candidate bad (1750-1756), except FUNCPARAM setup instructions.
3. Both the store and replacement read must be non-64-bit, non-complex INT32, non-llocal and non-volatile (1688-1695, 1822-1825). Volatile homes and reads are excluded or retained at 1691, 1789 and 1824.
4. All four operand positions are scanned (1729-1791). Widths and complex extents are computed at 1767-1773; direct overlapping stores set `bad`, indexed/block/other writes abort (1775-1784), and non-exact or volatile reads set `keep` (1785-1790). The entry store is removed only for `!bad && !keep` (1843-1847).
5. NOTHING for derived pointers. Only a direct non-lvalue STACKOFF whose own offset intersects `[lo,hi)` aborts (1760-1765). A base outside that range followed by pointer arithmetic or `STORE_INDEXED` is not resolved: the report.
6. `keep` prevents only the store deletion (1785-1790, 1843-1847); the pass never deletes a read. Exact reads are replaced at 1805-1841.
7. The function returns without rewriting for inline asm, label addresses, returns-twice calls, static-chain children, and parents with nested functions (1664-1666).
8. Collection stops at `PHF_MAX` candidates (1677-1678), and a call makes the whole pass return when candidates exceed the budget (1794-1803). Both paths leave the IR unchanged.
9. All candidate and alias scans finish before the rewrite loop (1728-1803 versus 1805-1848). The rewrites change operands and turn only entry STOREs into NOPs; no instruction is inserted or removed, so saved indices remain valid.
10. Entry check `ir->has_static_chain || (tcc_state && tcc_state->nb_nested_funcs > 0)` (1665) skips both static-chain children writing parent stack slots and parents whose stack slots may be captured.
11. NOTHING. An operand without a scalar width gets `hi - lo`, the extent of the homes, not its own size: one that starts below `lo` can be
    skipped although it reaches a home.
12. NOTHING in the pass: it does not ask for `addrtaken`.

**Tried.**

- 5: `/tmp/tinycc-review/param_home_fwd/param_home_fwd_2.c`, reduced from `gcc.dg/20020607-1.c`: host and -O0 print `1 0 0 0 0 0`; -O1/-O2/-Os print `1 0 7 0 0 7`; disabling `param_home_fwd` restores the host result. The dump shows `Addr[StackLoc[-20]]; STORE_INDEXED #8` writing the `-12` home whose read became `P3`. See the report.
- 5, second shape: `param_home_fwd_v/phfd_dwrite.c`, a plain STORE through `k ? &s.c : &g`: `6 6` for `9 6` at -O1 up. In the report.
- 5, read only: `phfd_dread.c` stayed right because all three entry stores were still there, so `Addr[StackLoc[-12]]` is inside
  `[lo,hi)` and the pass returns.
- 10: `phfb_nested.c` (the child writes) and `phfc_nestread.c` (the child reads) are wrong at -O1 up. See the report.
- 2, stack-word TEMP path: reached by `phfc_nesttemp.c`, with `-fno-pic` only, and wrong there because of condition 10. The five-word
  `param_home_fwd_3.c` is left alone with `-fno-pic` too; in `param_home_fwd_4.c` SRA had removed all candidate homes.
- 12: `phf_addrparam.c` stayed right because a scalar parameter reaches the home through a TEMP (`T0 <-- P0 [LOAD]`), which is no candidate.

**Open.** A correct (not miscompiled) rewrite of a stack-word TEMP was not seen. Condition 5 for a read without a write has no program.
Condition 11: no aggregate operand on a home was seen in a dump. Condition 12: whether an earlier pass can make a scalar parameter's
store `StackLoc <-- P` was not checked. The fourth operand of UMAAL was not attacked separately.

- verified: Claude Opus 5.5, 2026-12-03: the report is right and reproduced, and has a second shape; needs 10, 11 and 12 were missing, 10 is a
  bug; 7 claimed that ordinary calls cannot reach an unescaped home. `chk.sh` takes the dump and the IR interpreter run without the
  `-fno-pic` that run.py uses, so its dump can show a pass declining that rewrites in the program that ran.

## `phf_stack_word_load`

- hash: b42fb71c04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the entry LOAD defining TEMP vr from an incoming stack-argument word, or -1.

**Needs.**  1. the nearest earlier def is a plain int32 non-volatile param-slot LOAD
2. the stack word is not rewritten between the load and `before` (caller)

**Checked by.**  1: l.1647-1653. 2: caller, not read here.

**Tried.**  out/cov2.c (verifier, straddle: a 12-byte struct in r2, r3 and one stack word, read in a loop): same, 11 of 14 lines.

**Open.**  The backward scan does not stop at a jump target; relies on TEMP single def and the caller for 2. Deciding.
