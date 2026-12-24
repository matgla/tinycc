# Open bug reports

One file per known, unfixed tinycc bug: `docs/bugs/<short-slug>.md`. A bug
found but not fixed in the session that found it goes here; a session that
comes across a report here fixes it.

## Open reports — review tooling gaps, top priority (2026-12-06)

Found when the local review pipeline's stage-3 reports could not name or prove a root cause; the gaps were named by
the model that wrote the reports and checked against the tree. They come before the miscompile queues: every report
written without them is weaker.
barrel shifts print the same),
cannot run, e.g. with a computed goto).

## Open reports — local review pipeline (2026-12-06)

Found by local models (scripts/bugdesk_review.py, setup next35); each confirmed by hand before it was filed.

- [The device tcc reads the decimal DBL_MAX 3 ulp low (libc strtod is not correctly rounded)](device-strtod-dbl-max-rounds-low.md) (native compiler only, every level)
- [Inline asm %Q0 / %R0 / %H0 (Arm 64-bit operand halves) are refused: invalid operand reference after %](inline-asm-arm-q-r-h-operand-modifiers-rejected.md) (every level (front end))
- [Instructions still share an orig_index when the orig_index-keyed side tables are filled (179 in tests/ir_tests at -O2)](orig-index-still-shared-at-codegen.md) (-O1 up, latent)


- [-ffortify at -O0: a call of the program's own `sprintf`, defined after the call, is rewritten to __tcc_sprintf_chk and aborts](fortify-own-sprintf-defined-after-call-fortified.md) (-O0 only)



## Open reports — found by the formal checks (2026-12-02)

Wrong code in correct C unless it says otherwise; see [../ir_checks.md](../ir_checks.md) and
[../plans/formal_checks.md](../plans/formal_checks.md).
Alarms not explained yet: [../plans/queue_gcc_dg.md](../plans/queue_gcc_dg.md).

- [ssa:dead_loop (proven and rotated arm) and useless_function_body delete endless loops](dead-loop-endless-loops-proven-and-rotated-arm.md) (-O1 up)
- [-Wlifetime: use after a `drop` call says "freed" at -O0 and "moved" at -O1 and up (static inline callee)](inline-drop-message-differs.md) (message differs by -O)
- [-Wlifetime: owned members of local structs beyond the 64th in a function are silently not checked](lifetime-owned-member-slots-cap-64.md) (false negative)
- [-Wlifetime `lt_sobj_prepare`: a use after free through `c ? span_of(b1) : span_of(b2)` is missed](lifetime-lt-sobj-prepare-drops-multi-def-ternary.md) (false negative)
- [-Wlifetime slot check: a local's address copied to a variable or stored: not followed, and not said](slot-address-to-variable-unfollowed.md) (false negative)
- [`-Wnull-dereference` (`tcc_ir_null_deref_check`): `NULL + offset` (`p->b`, `p[1]`) silently disappears](lifetime-null-deref-folded-offset-missed-opt.md) (diagnostics, -O1 up)
- [`tcc_load_alacarte` extracts static archive members for weak undefined (`STB_WEAK`) symbols](tcc-load-alacarte-pulls-weak-undefs.md) (linker, every level)

## Open reports — code-size corpus gaps (2026-12-04)

Found while recovering the bench code-size corpus (`optdiff.py`). The four type features are a USER DECISION
(2026-12-04: add them); `__bf16` needs `_Float16` first, wide `_BitInt` needs the up-to-64 one first.

- [`_Complex _Float16`: `+` and `*` give wrong values](half-float-builtins-complex.md) (miscompile, every level)
- [x86_64: `_Float16` code does not link, the runtime has no binary16 helpers](half-float-hard-abi-convert-helpers.md) (x86_64, every level)

## Open reports — fresh-clone `make test` (2026-12-03)

- [asm symbol names cannot contain `$` (`.global $g` is rejected)](asm-symbol-name-dollar-rejected.md) (low)
- [irexec: `__emulm` in newlib cephes_emath.c differs after regalloc, plain configure only](irexec-cephes-emulm-frame-arg-plain-config.md) (-O2)
- [Linker script: ASSERT(expr, "message") is accepted and never checked](ld-script-assert-ignored.md) (every level (link step))
- [Linker script: `. = . + N` / `. = ALIGN(n)` after input sections is lost in the symbols that follow](ld-script-dot-advance-after-inputs-lost.md) (every level (link step))
- [Inline asm operand on a big-endian `scalar_storage_order` bit-field reads and writes the wrong bits](asm-operand-big-endian-bitfield-read-as-little-endian.md) (every level)
- [x86_64: `asm goto` with an output is refused with `unknown opcode 'b'`](x86-asm-goto-outputs-emit-arm-branch.md) (x86_64)
- [A block-scope compound literal of an over-aligned type is not aligned to it](compound-literal-over-aligned-type-not-aligned.md) (every level)
- [A captured variable's folded address used directly as an ALU operand is loaded instead of computed](chain-rel-address-alu-operand-loaded.md) (latent)

## Not here: performance

Slow but correct code is not a bug report: it goes to [../plans/perf/](../plans/perf/README.md).

## Format

```
# <one-line statement of the defect>

**Status:** open · **Severity:** correctness (miscompile) | performance | ... · **Found:** YYYY-MM-DD (how) · **Reported by:** <human | LLM name and version, e.g. claude-opus-5-5, qwen3-coder-30b>

## Summary
## Reproducer        (C source + -O level + the wrong output or code)
## Root cause        (file:function, what check is missing)
## Regression lock   (unit test pinning the current behaviour, if any)
## Likely fix
```

`**Reported by:**` names who found the bug. For an LLM-written report, use the
model name and version as exact as you know it (`claude-sonnet-5-5`,
`qwen3-coder-30b`), so a pattern of bad or good reports can be traced to a
model; use `human` for hand-written ones. Fuzzer-filed reports use `fuzzer`.

`**Tags:** gap` marks a report found by auditing the `IR_LEGACY_GAP` markers
(`grep -rn IR_LEGACY_GAP source`): a check an optimizer helper never made.  It
may have no reproducer yet; the severity line says whether it is confirmed.
Fixing one usually means deleting its gap marker.

Reports auto-filed by the fuzzer are named `fuzz_<profile>_seed<N>.md`, with
the seed's generated source frozen at `repro/fuzz_<profile>_seed<N>.c`.
`tests/fuzz/triage_olevels.sh` files one per triaged divergent seed via
`tests/fuzz/bug_report.py` — a no-op when a report with that filename already
exists, so re-sweeps never duplicate (delete the report in the fixing commit
first, per the rule below). They arrive from the template above with the
triage table filled in and Root cause/Likely fix still open; treat them like
any hand-written report.

When fixed: flip any `_bug` unit-test lock the report names, add an IR test,
and delete the report in the fixing commit (git history keeps it).
