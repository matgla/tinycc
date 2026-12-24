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
- [switch_call_replace gives every replayed store the vreg's value at return, not at the store](switch-ipc-replay-uses-final-vreg-values.md) (-O2 up)
- [drop-unused-statics drops a static named only in a static inline function's VLA parameter bound (undefined symbol at link)](prune-drops-static-named-only-in-vla-param-bound.md) (-O1 up)
- [-mfloat-abi=hard: a call through a pointer to a variadic function passes doubles in d0/d1](hardfloat-indirect-variadic-call-uses-vfp.md) (every level (-mfloat-abi=hard only))
- [A stack-passed struct or `_Complex` parameter captured by a nested function is only partly copied into its frame home](nested-captured-stack-composite-param-partly-copied.md) (every level)
- [Inline asm %Q0 / %R0 / %H0 (Arm 64-bit operand halves) are refused: invalid operand reference after %](inline-asm-arm-q-r-h-operand-modifiers-rejected.md) (every level (front end))
- [Instructions still share an orig_index when the orig_index-keyed side tables are filled (179 in tests/ir_tests at -O2)](orig-index-still-shared-at-codegen.md) (-O1 up, latent)

- [A bad escape in a `.macro` body string is diagnosed where the macro is invoked, not where the body is written](asm-macro-body-string-bad-escape-diagnosed-at-invocation.md) (every level (integrated assembler; diagnostics))
- [x86_64 inline asm rejects the SSE register constraint `x`](inline-asm-x86-x-constraint-rejected.md) (every level)
- [The inline-asm prolog parks a permuted input on the stack as raw halfwords outside ot(): the register-content caches keep believing the popped register holds what an earlier operand load left there](asm-input-load-park-pop-outside-ot.md) (every level (no reproducer yet, found by reading))
- [A local declared _Alignas(16) / aligned(16) is only 4-byte aligned: the frame never realigns past AAPCS 8 bytes](overaligned-local-slot-not-aligned.md) (every level)
- [-Wlifetime: `= undefined` declared at the start of a do-while body is not re-declared on the back edge, a read before any write is not reported; also a declaration at the start of a `switch` case, plain C -Wuninitialized included](ua-decl-not-reapplied-on-loop-back-edge.md) (every level (IR check))
- [-Wlifetime: a `?:` with an arm that points elsewhere is accepted into a `borrows(member)` member](lifetime-field-borrow-ternary-wrong-arm-accepted.md) (every level)
- [-Wlifetime: &y given to an inlined callee's owned out-parameter is a false 'address goes where it may be written' error at -O1 up](lifetime-inlined-out-param-address-untracked.md) (-O1 up)

- [-ffortify at -O0: a call of the program's own `sprintf`, defined after the call, is rewritten to __tcc_sprintf_chk and aborts](fortify-own-sprintf-defined-after-call-fortified.md) (-O0 only)
- [-ffp-offset-cache reuses a callee-saved register that no longer holds the frame address (never invalidated at joins or writes)](fp-offset-cache-stale-register-after-join.md) (-O1 up (only with -ffp-offset-cache))
- [-Wlifetime: a call result that borrows(a, b) from two different owned arguments is not followed (use after free silent)](lifetime-borrows-two-owners-result-not-followed.md) (every level)
- [-Wtautological-compare misses `n + __real__ z == n + __real__ z` (a __real__/__imag__/__extension__ operand after a binary operator)](self-comparison-missed-after-real-imag-extension.md) (every level (front end))
- [x86_64 asm: "+m"(*p) with p in a clobbered register is refused ("could not be satisfied") when the free registers hold live values](x86-asm-mem-operand-address-reg-refused-when-free-regs-hold-live-values.md) (-O0 (rw4.c); -O1 up with more live values (rw1.c))
- [-fmodule-header: an error in an exported piece names the next declaration's line; in the export block's last piece a false "the export block has no closing '}'" follows](module-header-piece-error-next-line-and-false-no-closing-brace.md) (every level (front end diagnostic))
- [#pragma comment(option, "-mfloat-abi=soft") in a hard-float build: float ops become __aeabi calls the allocator does not model](pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md) (every level)
- [Link without -T (x86_64): a variable named end is overwritten by the layout end, references to end/__bss_start fail with undefined symbol](link-without-script-boundary-symbols-end-bss-start.md) (every level (link step))
- [goto to a grandparent's __label__ from a doubly nested function is rejected: "label used but not defined"](nested-goto-from-depth2-nested-fn-label-undefined.md) (every level)

- [-Wdangling-pointer: a pointer to a block-scope scalar used after its block is not reported](dangling-block-scope-scalar-not-checked.md) (every level)
- ["label 'x' used but not defined" is reported at the function's closing brace, not at the `goto`](undefined-label-error-reported-at-function-end.md) (every level (front end))
- [ARM inline asm refuses `vmov.f32 sN, #imm` and `vmov Rt, Rt2, Sm, Sm1` / `vmov Sm, Sm1, Rt, Rt2`](thumb-asm-vmov-immediate-and-two-single-forms-rejected.md) (every level (compile error))
- [-Wdangling-pointer: a block-local address stored in a struct member, array element, global or through &q is not followed](dangling-block-address-stored-in-memory-not-followed.md) (every level)
- [-Wdangling-pointer: a block-local address that passes through ?: (a temp set in two blocks) is not followed](dangling-block-address-through-ternary-temp-not-followed.md) (every level)
- [-Wlifetime: drop parameter's members freed through a local alias, or a ?-drop parameter on its null path, are reported "not freed"](lifetime-drop-param-alias-or-null-path-false-not-freed.md) (every level)
- [-Wlifetime: an out pointer parameter copied into a local (or &x taken) is silently no longer checked for 'not written'](lifetime-out-param-copy-silences-not-written.md) (every level)
- [-Wlifetime: r = s.a (restrict view of one member) makes a write to another member s.b an error](restrict-member-borrow-whole-object-false-error.md) (every level)
- [Assembler `.long 2f - 1f` / `end - start` with a label defined later is refused: invalid operation with label](asm-forward-label-difference-rejected.md) (every level (assembler))
- [Cortex-M23 (armv8-m.base) / armv6-m: a&b, a<<b, a*b (-O0) and a/b, a*3 (every level) stop with thop_emit: no variant matched](armv8m-base-v6m-codegen-refuses-basic-int-ops.md) (-O0 for and/lsl/mul, every level for sdiv and mul-by-3)
- [`long long` to `__bf16` rounds twice (through `double`), constant and run time](int64-to-bf16-rounds-twice.md) (every level)
- [x86_64 asm: movabs / movabsq is an unknown opcode](x86-asm-movabs-mnemonic-unknown.md) (every level)
- [`.ifc` and `.ifnc` are refused: their string comparison is not evaluated, only their nesting is counted](asm-ifc-ifnc-string-comparison-not-evaluated.md) (every level)
- [-Wlifetime: &x of an `= undefined` variable given to an inlined callee's in/inout parameter is not reported at -O1 up](yasc-undefined-address-to-inlined-in-param-not-reported.md) (-O1 up)


## Open reports — found by the formal checks (2026-12-02)

Wrong code in correct C unless it says otherwise; see [../ir_checks.md](../ir_checks.md) and
[../plans/formal_checks.md](../plans/formal_checks.md).
Alarms not explained yet: [queue_gcc_dg.md](queue_gcc_dg.md).

- [SSA: no phi in the entry block when it is a loop header](cfg-entry-loop-header-misses-phi.md) (-O1 up)
- [ssa:dead_loop (proven and rotated arm) and useless_function_body delete endless loops](dead-loop-endless-loops-proven-and-rotated-arm.md) (-O1 up)
- [param_nocapture: bits numbered by PARAM vreg, read by argument index](nocapture-param-bit-is-vreg-position.md) (-O1 up)
- [param_home_fwd forwards a parameter word over an indexed write through a derived pointer](param-home-fwd-ignores-derived-pointer-store.md) (-O1 up)
- [sret_nrvo merges two live objects whose addresses are compared](sret-nrvo-merged-objects-compare-equal.md) (-O1 up)
- [ssa:load_cse takes `(&a[i] - base) + dst` for an address inside `a`](load-cse-confines-address-difference-to-symbol.md) (-O1 up)
- [ssa:load_cse forwards a narrow constant without the load's extension](load-cse-narrow-constant-ignores-load-sign.md) (-O1 up)
- [ssa:loop_const_sim computes 0 for a loop that adds conditionally](loop-const-sim-rotated-conditional-sum.md) (-O2, -Os)
- [Memory SSA: the phi of the entry block has no operand for the function's entry](mem-ssa-entry-block-phi-misses-entry.md) (only with `TCC_MEM_SSA_FWD=1`)
- [stack_addr_cse replaces a later `&a[k]` by an earlier one that does not dominate it or is redefined on a back edge](stack-addr-cse-ignores-control-flow.md) (-O1 up, plain C)
- [__builtin_dynamic_object_size of a `const` pointer from `malloc(n)` reads the later `n` in a loop body](dy-objsize-const-ptr-loop-back-edge.md) (every level, -O0 included)
- [local_only_body_elide deletes a store through a pointer that may also be a parameter](local-only-body-elide-coalesced-phi.md) (-O2, -Os)
- [ssa:gvn counts a pointee write through a PARAM as a write to its own cell](gvn-param-mutated-counts-pointee-writes.md) (missed optimisation)
- [sret_nrvo builds an over-aligned local in the caller's buffer, which has only the return type's alignment](nrvo-overaligned-local-loses-alignment.md) (-O1 up)
- [A designated-initializer store through an anonymous-union member is alias-marked, against the union_member contract](anon-union-designator-store-not-marked-union.md) (latent; not a miscompile today)
- [SIGSEGV of the compiler on six gcc.dg files](crashes-on-gcc-dg.md)
- [A view of a local whose block has ended is accepted](yasc-view-of-ended-block-accepted.md)
- [-Wlifetime: `*r` of `inout char *?owned *r` is not followed](yasc-owned-target-of-parameter-not-followed.md) (double frees accepted)
- [-Wlifetime: a view stored in a local struct's member does not borrow from the owner](borrow-into-local-struct-member.md) (false negative)
- [-Wlifetime: use after a `drop` call says "freed" at -O0 and "moved" at -O1 and up (static inline callee)](inline-drop-message-differs.md) (message differs by -O)
- [-Wlifetime: a correct function with correlated conditions gets "may be used after it was moved" once it has ~4100 blocks](lifetime-context-budget-false-positive.md) (false positive)
- [-Wlifetime: owned members of local structs beyond the 64th in a function are silently not checked](lifetime-owned-member-slots-cap-64.md) (false negative)
- [-Wlifetime slot check: a local's address copied to a variable or stored: not followed, and not said](slot-address-to-variable-unfollowed.md) (false negative)
- [-Wlifetime slot check: a local struct moved out by value (return, `*r = b`, by-value argument) is reported as leaking](slot-struct-move-out-leak.md) (false positive)
- [`_Thread_local` / `thread_local` is not implemented](thread-local-not-implemented.md) (rejects correct code)
- [yasc: a member's non-null fact is lost when the callee that re-checks it is inlined](yasc-null-fact-lost-after-inlined-null-check.md) (false positive)
- [A 64-bit inline-asm input operand that is a value, not a constant, has only its low word loaded](asm-input-int64-register-value-loses-high-word.md) (-O0 up, inline asm; left open by the fix above)
- [-Wlifetime: an owned local returned, stored or handed on after one of its owned members was freed is accepted](owned-local-returned-with-freed-member.md) (false negative)
- [ssa_opt_run_gens calls only the first generator of each opcode: `arm_mul_to_shl` and `arm_mla_accum_add_imm` never run](ssa-run-gens-second-generator-per-opcode-never-runs.md) (missed optimisation)
- [lexpand's first ASSIGN coalesces away the definition of a vreg another vstack entry still reads](lexpand-coalesce-destroys-shared-vreg.md) (every level, -O0 included, `__builtin_mul_overflow`)
- [a tagged compile-error test passes when the compiler crashes after the expected diagnostic](tagged-compile-error-tests-ignore-compiler-crash.md) (test harness)
- [`asm_int_expr` narrows every directive operand to `int`: sizes and counts above 32 bits are silently truncated](asm-int-expr-truncates-sizes-and-counts.md) (every level, integrated asm)
- [Inline asm output to a `scalar_storage_order("big-endian")` member via `"=m"` or `asm goto` crashes with internal error](asm-output-sso-big-endian-memory-and-goto.md) (every level, inline asm)
- [`-Wlifetime` (`lt_takes_return`): returning an inlined `takes(p)` call produces a false error](lifetime-takes-return-inlined-takes-false-error.md) (diagnostics, -O1 up)
- [`-Wlifetime` (`un_agg_check`): `&s` of an `= undefined` aggregate passed to an inlined `in`/`inout` parameter is not reported](lifetime-un-agg-inlined-in-param-not-reported.md) (diagnostics, -O1 up)
- [`-Wnull-dereference` (`tcc_ir_null_deref_check`): `NULL + offset` (`p->b`, `p[1]`) silently disappears](lifetime-null-deref-folded-offset-missed-opt.md) (diagnostics, -O1 up)
- [`attr_format_end` leaks the `$`-operand table when a `-Werror=format` error ends the compilation inside `fmt_run`](format-run-used-array-leaked-when-error-unwinds.md) (memory leak, fatal-error path)
- [x86_64 inline asm rejects a matching constraint in a non-first alternative (`"r,0"`)](x86-asm-multi-alt-matching-constraint-rejected.md) (x86_64 backend, every level)
- [`diag_state_at_ex` misses active `#pragma GCC diagnostic` after a `#line` directive moves `line_num` backwards](diag-state-at-misses-pragma-after-backward-line-directive.md) (diagnostics, every level)
- [`tcc_load_alacarte` extracts static archive members for weak undefined (`STB_WEAK`) symbols](tcc-load-alacarte-pulls-weak-undefs.md) (linker, every level)

## Open reports — code-size corpus gaps (2026-12-04)

Found while recovering the bench code-size corpus (`optdiff.py`). The four type features are a USER DECISION
(2026-12-04: add them); `__bf16` needs `_Float16` first, wide `_BitInt` needs the up-to-64 one first.

- [The 32-bit type macros are `int`, but arm-none-eabi-gcc predefines them as `long int`](int32-type-macros-differ-from-gcc.md) (gcc compatibility, type identity only; found fixing the report above)
- [`__builtin_*f16`, the imaginary `f16` suffix and `_Complex _Float16` are missing](half-float-builtins-complex.md) (rejects valid C23; found verifying the report above)

## Open reports — fresh-clone `make test` (2026-12-03)

- [asm symbol names cannot contain `$` (`.global $g` is rejected)](asm-symbol-name-dollar-rejected.md) (low)
- [irexec: `__emulm` in newlib cephes_emath.c differs after regalloc, plain configure only](irexec-cephes-emulm-frame-arg-plain-config.md) (-O2)
- [`-Walloc-mul-overflow` is silent for malloc/realloc from the yasc libc module](alloc-mul-overflow-misses-module-libc.md) (missing diagnostic)

## Open reports — kernel compiler inefficiencies (2026-10-12 battery)

The [battery index](kernel-bottlenecks-2026-10-12.md) holds the method, the
per-call pairing and the current numbers: after the 2026-10-14 fixes (round 4,
`merge/lc-2026-10-14-7`) the tcc kernel executes **24,273,837 kernel-only
instructions versus 20,435,550 for LLVM (1.188×)**, all 15 workload outputs
matching (round 3 measured 24,100,190 / 1.179×; the same-session base measured
24,118,198, so the difference is battery noise).

Performance (several partly fixed 2026-10-13; each report lists only what is
left):
[access_ok read variant / `_irq_svcall` site](kernel-uaccess-access-ok-outlined-bool-tail.md),
[mem.eql call boundary](kernel-mem-eql-outlined-generic-equality.md),
[ROMFS header return copies](kernel-romfs-fileheader-return-copies.md),
[ROMFS load reader tail](kernel-romfs-load-name-scan-and-reader-tail.md),
[path iterator `get_file_header` registers / `last`](kernel-componentiterator-marshalling-blocks-inlining.md),
[u64 known-zero high word](kernel-u64-zero-high-shift.md),
[validate copy-local round-trip](kernel-validate-reused-copy-local-roundtrip.md)
(a fix exists on branch `fix/validate-copy-local` but needs a memory cap),
[noreturn guard LR save](kernel-noreturn-call-cfg-fallthrough.md),
[template replay](kernel-template-replay-invariant-spill-reload.md),
[Wyhash pair repacking](kernel-wyhash-pair-repacking-spills.md)
(extract widths and 8-byte frame growth fixed; residual spill pressure remains).

Performance, tcc against gcc -O2 on yasvi (2026-12-02), by the effect seen in its loops:
[a `uxtb` after `ldrb` for an inlined `char` parameter](perf-uxtb-after-ldrb-inlined-char-param.md),
[yasc slice member copies](perf-yasc-slice-member-copies.md),
[a range test is two compares](perf-range-test-two-compares.md),
[the bool of an inlined predicate is not threaded](perf-inlined-bool-not-threaded.md),
[a loop with a call or an inlined search is not rotated](perf-loop-with-call-or-inlined-search-not-rotated.md),
[field loads are not hoisted](perf-loop-field-loads-not-hoisted.md).

Not a compiler defect, kept as a runtime lever:
[malloc free-list scan under heap-layout shift](malloc-free-list-scan-heap-base-shift.md)
(userspace libc; active-pool failed searches cached, measured libc work -22%;
successful first-fit scans still depend on heap layout).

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
