# source/frontend/gen/stmt/block.c

## `gen_return_emit`

- hash: 470877cf19
- status: draft
- report: vla-struct-return-copied-after-sp-restore.md, cleanup-attribute-runs-before-return-value-is-read.md, vla-complex-return-loses-imaginary-part.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Emits a `return`: fixes the operand in some cases, runs the scope exits (cleanups, defers, VLA restore), then
emits RETURNVALUE / the struct copy, or inside an inline expansion writes (or redirects) the inline return slot.

**Needs.**
1. A scalar lvalue operand is read before SP is restored past a VLA it may lie in.
2. A struct or `_Complex` operand is copied out before SP is restored past a VLA it may lie in.
3. The early load of (1) keeps the whole value for every type that reaches it.
4. The value is fixed before `__attribute__((cleanup))` calls run (lvalue read first).
5. The value is fixed before defer bodies run.
6. VT_CMP / VT_JMP operands survive the code emitted by cleanups.
7. The inline struct redirect happens only on the first return, with no earlier copy.
8. The redirect target is a plain local whose bytes stay intact until the caller reads them.
9. The inline scalar path materialises flags and lvalues, and writes a narrow type as a whole extended word.
10. The inline scalar path keeps the whole value for `_Complex`.
11. Under -b, the value is read before the regions are deleted.
12. At an error exit, the RETURNVALUE just emitted is the one recorded.

**Checked by.**
1. 437-455
2. NOTHING (437 excludes struct): bug, see report (hit at -Os, out/k.c)
3. NOTHING for `_Complex`: out/c.c differs already at -O0 (judge "o0", imaginary part lost); the fixed-array control
   out/c2.c is "same". Bug, see report vla-complex-return-loses-imaginary-part.md
4. NOTHING: `defer_settle_return_value` skips entries with `type.t == 0`, which are the cleanup attribute (defer.c).
   Wrong from -O0: out/a.c (global and the cleaned variable itself), out/h.c (struct and scalar, inline functions),
   out/l.c. Bug, see report cleanup-attribute-runs-before-return-value-is-read.md
5. 457-458 (`defer.c: defer_settle_return_value`)
6. NOTHING
7. 486-487
8. 486 (`vtop->vr == -1`, local lvalue) only
9. 527, 534-545, 559-563
10. NOTHING
11. 470-471 (scalar); structs rely on bcheck deletion not changing bytes
12. 578-579 (`lifetime.c: tcc_ir_lt_error_return` checks the op)

**Tried.**
- 1: int, long long, double, signed char from a VLA, one in an inline function (out/o.c): same, 447-454 ran.
- 6: inline and noinline `return a > b;`, `a && b`, `*p + 1` with a cleanup call (out/m.c): same.
- 6: `return a > b;` and `return a && b;` with a cleanup call (out/b.c): judge "missed", but output did not differ; out/l.c
  `return g > 3;` showed only the problem of (4).
- 8: by-value and const params returned, array element, compound literal, packed member, nested expansions
  (out/f.c, out/g.c, out/i.c): same.
- 10: `static inline` functions returning `_Complex` (out/e.c, out/n.c): same, but 527-571 did not run, so the
  condition was never reached. Not attacked.
- 9: narrow, bool, bitfield and 64-bit returns (out/j.c), inline `return *p;` and narrow return (out/m.c): same.

**Open.**
- o0 programs: out/a.c, out/h.c, out/l.c are (4), report cleanup-attribute-runs-before-return-value-is-read.md;
  out/c.c is (3), report vla-complex-return-loses-imaginary-part.md (its struct half prints right). All four
  confirmed wrong at -O0 and -O1.
- A cleanup that modifies the returned struct local itself: the hosts disagree (out/d.c), not judged.
- Not exercised: defer / errdefer and error exits (yasc, no host), -b (463-473).

