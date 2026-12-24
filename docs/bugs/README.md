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

- [A bad escape in a `.macro` body string is diagnosed where the macro is invoked, not where the body is written](asm-macro-body-string-bad-escape-diagnosed-at-invocation.md) (every level (integrated assembler; diagnostics))
- [The inline-asm prolog parks a permuted input on the stack as raw halfwords outside ot(): the register-content caches keep believing the popped register holds what an earlier operand load left there](asm-input-load-park-pop-outside-ot.md) (every level (no reproducer yet, found by reading))
- [A local declared _Alignas(16) / aligned(16) is only 4-byte aligned: the frame never realigns past AAPCS 8 bytes](overaligned-local-slot-not-aligned.md) (every level)

- [-ffortify at -O0: a call of the program's own `sprintf`, defined after the call, is rewritten to __tcc_sprintf_chk and aborts](fortify-own-sprintf-defined-after-call-fortified.md) (-O0 only)

- [Assembler `.long 2f - 1f` / `end - start` with a label defined later is refused: invalid operation with label](asm-forward-label-difference-rejected.md) (every level (assembler))
- [Cortex-M23 (armv8-m.base) / armv6-m: a&b, a<<b, a*b (-O0) and a/b, a*3 (every level) stop with thop_emit: no variant matched](armv8m-base-v6m-codegen-refuses-basic-int-ops.md) (-O0 for and/lsl/mul, every level for sdiv and mul-by-3)
- [`.ifc` and `.ifnc` are refused: their string comparison is not evaluated, only their nesting is counted](asm-ifc-ifnc-string-comparison-not-evaluated.md) (every level)


## Open reports — found by the formal checks (2026-12-02)

Wrong code in correct C unless it says otherwise; see [../ir_checks.md](../ir_checks.md) and
[../plans/formal_checks.md](../plans/formal_checks.md).
Alarms not explained yet: [../plans/queue_gcc_dg.md](../plans/queue_gcc_dg.md).

- [ssa:dead_loop (proven and rotated arm) and useless_function_body delete endless loops](dead-loop-endless-loops-proven-and-rotated-arm.md) (-O1 up)
- [-Wlifetime: a view stored in a local struct's member does not borrow from the owner](borrow-into-local-struct-member.md) (false negative)
- [-Wlifetime: use after a `drop` call says "freed" at -O0 and "moved" at -O1 and up (static inline callee)](inline-drop-message-differs.md) (message differs by -O)
- [-Wlifetime: owned members of local structs beyond the 64th in a function are silently not checked](lifetime-owned-member-slots-cap-64.md) (false negative)
- [-Wlifetime `lt_sobj_prepare`: a use after free through `c ? span_of(b1) : span_of(b2)` is missed](lifetime-lt-sobj-prepare-drops-multi-def-ternary.md) (false negative)
- [-Wlifetime slot check: a local's address copied to a variable or stored: not followed, and not said](slot-address-to-variable-unfollowed.md) (false negative)
- [`_Thread_local` / `thread_local` is not implemented](thread-local-not-implemented.md) (rejects correct code)
- [A 64-bit inline-asm input operand that is a value, not a constant, has only its low word loaded](asm-input-int64-register-value-loses-high-word.md) (-O0 up, inline asm; left open by the fix above)
- [`asm_int_expr` narrows every directive operand to `int`: sizes and counts above 32 bits are silently truncated](asm-int-expr-truncates-sizes-and-counts.md) (every level, integrated asm)
- [Inline asm output to a `scalar_storage_order("big-endian")` member via `"=m"` or `asm goto` crashes with internal error](asm-output-sso-big-endian-memory-and-goto.md) (every level, inline asm)
- [`-Wnull-dereference` (`tcc_ir_null_deref_check`): `NULL + offset` (`p->b`, `p[1]`) silently disappears](lifetime-null-deref-folded-offset-missed-opt.md) (diagnostics, -O1 up)
- [`tcc_load_alacarte` extracts static archive members for weak undefined (`STB_WEAK`) symbols](tcc-load-alacarte-pulls-weak-undefs.md) (linker, every level)

## Open reports — code-size corpus gaps (2026-12-04)

Found while recovering the bench code-size corpus (`optdiff.py`). The four type features are a USER DECISION
(2026-12-04: add them); `__bf16` needs `_Float16` first, wide `_BitInt` needs the up-to-64 one first.

- [The 32-bit type macros are `int`, but arm-none-eabi-gcc predefines them as `long int`](int32-type-macros-differ-from-gcc.md) (gcc compatibility, type identity only; found fixing the report above)
- [`_Complex _Float16`: `+` and `*` give wrong values](half-float-builtins-complex.md) (miscompile, every level)
- [x86_64: `_Float16` code does not link, the runtime has no binary16 helpers](half-float-hard-abi-convert-helpers.md) (x86_64, every level)

## Open reports — fresh-clone `make test` (2026-12-03)

- [asm symbol names cannot contain `$` (`.global $g` is rejected)](asm-symbol-name-dollar-rejected.md) (low)
- [irexec: `__emulm` in newlib cephes_emath.c differs after regalloc, plain configure only](irexec-cephes-emulm-frame-arg-plain-config.md) (-O2)

## Not here: performance

Slow but correct code is not a bug report: it goes to [../plans/perf/](../plans/perf/README.md). One is still here because its
fix is on its way: [field loads are not hoisted](perf-loop-field-loads-not-hoisted.md).

## Open reports — found while fixing (2026-12-23)

- [x86_64 -O1 up: a `long long` computation on an inlined constant argument is folded at 32 bits](x86-inlined-ll-const-arg-shift-truncated.md) (x86_64)
- [x86_64: functions placed in `.init_array.NNNNN` sections are never run](x86-init-array-priority-sections-not-run.md) (x86_64)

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
