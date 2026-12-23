# Open bug reports

One file per known, unfixed tinycc bug: `docs/bugs/<short-slug>.md`. A bug
found but not fixed in the session that found it goes here; a session that
comes across a report here fixes it.

## Open reports — review tooling gaps, top priority (2026-12-06)

Found when the local review pipeline's stage-3 reports could not name or prove a root cause; the gaps were named by
the model that wrote the reports and checked against the tree. They come before the miscompile queues: every report
written without them is weaker.
[IR dumps leave out the orig_index side tables](ir-dump-hides-orig-index-side-tables.md) (two CMPs with different
barrel shifts print the same),
[dump sections do not name the function](ir-dump-sections-do-not-name-function.md) (no IR at all for a function irexec
cannot run, e.g. with a computed goto).

## Open reports — local review pipeline (2026-12-06)

Found by local models (scripts/bugdesk_review.py, setup next35); each confirmed by hand before it was filed.
- [tccpp: _Pragma pack push in saved function body underflows file-scope pack pop at -O1/-O2/-Os](tccpp-pragma-pack-push-saved-body-pop-underflow.md) (-O1 up)
- [`returns_twice` is ignored: a setjmp under another C name is miscompiled at -O1, -O2 and -Os](returns-twice-attribute-ignored-name-list.md) (-O1 up)
- [branch_thread inserts instructions without moving frame scope ends](ra-branch-thread-stale-frame-scope-end.md) (-O1 up)
- [string_calls drops the asm label of a redirected string function](string-calls-ignores-asm-label.md) (-O1 up)

- [&a of a VLA gives the address of the slot holding its base pointer, so (*p)i reads garbage](vla-address-of-gives-slot-address.md) (every level)
- [-ffortify: dynamic object size of malloc(n) is read after later arguments assign n](fortify-dynamic-object-size-read-after-later-args.md) (every level)
- [post_type evaluates a local VLA bound's side effects in a dead ?: arm, sizeof(sizeof(...)), _Alignof and the unchosen __builtin_choose_expr arm](vla-bound-evaluated-in-unevaluated-operand.md) (every level)
- [An inner VLA parameter bound (int an, int n) is replayed at entry and binds to the later parameter instead of the outer name](vla-param-bound-binds-later-parameter.md) (every level)
- [A parameter array bound with a side effect (a0 * i++ + 3) folds to a constant and the side effect is never evaluated at entry](vla-param-bound-side-effect-dropped-when-folded.md) (every level)
- [The bound of a pointer-to-VLA parameter int (*q)n is filed under the array Sym, func_vla_arg never finds it, sizeof *q reads an uninitialized slot](vla-pointer-param-bound-never-evaluated.md) (every level)
- [int (a2)3 is built as int a32: the outer suffix wraps a parenthesised array](paren-declarator-array-suffix-wraps-inner-array.md) (every level)
- [Parameter int (*v)n: the VLA row size is never computed; sizeof *v / vi read an unwritten stack slot](vla-pointer-parameter-row-size-never-computed.md) (every level)
- [__builtin_fpclassify with a non-constant operand always yields 0 (warning only)](fpclassify-runtime-always-zero.md) (every level)
- [Static initializer confuses a string's or compound literal's address with its contents ((uintptr_t)"hello", (char *){"abc"})](static-init-anon-symbol-address-vs-contents-confused.md) (every level)
- [static _Complex long long z = 5; stores -16 as the real part](static-init-complex-long-long-writes-frame-offset.md) (every level)
- [__builtin_{add,sub,mul}_overflow on 64-bit operands reads an operand after storing through a result pointer that aliases it](ovf-64bit-operand-reread-after-store-through-result.md) (every level)
- [A full-width bit-field loses VT_BITFIELD under #pragma pack or a packed attribute after }, so it is byte-aligned](full-width-bitfield-ignores-pragma-pack-and-trailing-packed.md) (every level)
- [#line N "name": escape sequences in the file name are kept, so __FILE__ has doubled backslashes](line-directive-filename-escapes-not-processed.md) (every level (preprocessor))
- [tccpp: _Pragma("pop_macro") in a replacement list acts after the rest of the list is expanded (prints 2, hosts 1)](pragma-operator-in-macro-acts-after-whole-list-expanded.md) (every level)
- [Hex floating constants are rounded twice (to double, then to float / subnormal)](hex-float-literal-double-rounding.md) (every level)
- [GNU imaginary integer constants (5000000000LLi, 0xffffffffUi) are always _Complex int, truncated to 32 bits](imaginary-integer-constant-truncated-to-int.md) (every level)
- [select pass folds CMP/SELECT when a VAR-held global address's diamond def misses a later control-flow entry](select-diamond-var-addr-reentry-misfold.md) (-O1 up)
- [sizeof(struct After) wrong at -O1+: #pragma pack state leaks through _Pragma restart in next()](pack-state-leak-through-pragma-restart.md) (-O1 up)
- [`_Pragma("pack(push,1)")` inside a saved function body is applied immediately instead of deferred as a `TOK_PACK_REPLAY` marker, causing pack-stack underflow at file scope (tccpp / handle_pragma_operator)](pragma-pack-push-in-saved-body-not-deferred.md) (-O1 up)
- [A positional initializer after a nested designator goes to the next outer element](positional-after-nested-designator-skips-subobject.md) (every level)
- [A non-ASCII narrow literal concatenated after a wide one is widened byte by byte](wide-concat-narrow-piece-widened-bytewise.md) (every level)
- [Inline compare-exchange: `(signed char *)&unsigned_char_local` as expected is compared with the wrong extension](inline-cas-punned-local-expected.md) (-O1 up (-minline-atomics))
- [try_inline_multi3 stores the 128-bit product with STRD into a misaligned (packed) result](multi3-store-misaligned-result.md) (-O1 up)
- [switch_call_replace gives every replayed store the vreg's value at return, not at the store](switch-ipc-replay-uses-final-vreg-values.md) (-O2 up)
- [A noreturn declaration through a typedef or __typeof__ function type marks the shared type Sym: other functions of that type lose the code after their calls](noreturn-attribute-written-on-shared-function-type.md) (every level (-O0 wrong output, -O1 hangs, -O2 crashes))
- [drop-unused-statics drops a static named only in a static inline function's VLA parameter bound (undefined symbol at link)](prune-drops-static-named-only-in-vla-param-bound.md) (-O1 up)
- [Leaving a nested VLA scope also frees an alloca block made in the enclosing VLA scope](vla-scope-exit-frees-alloca.md) (every level)
- [Digraphs <: :> <% %> %: %:%: are not recognized](digraphs-not-recognized.md) (every level)
- [u"...", U"...", u8"..." strings and u'x', U'x', u8'x' character constants are rejected](utf16-utf32-utf8-string-and-char-prefixes-rejected.md) (every level)
- [A constant _Complex double division in a static initializer is "not constant"](complex-double-division-static-initializer-not-constant.md) (every level)
- [x86_64-tcc does not link when built at -O0: fp2.c calls the PTR_SIZE==4-only lbuild](x86-64-build-at-o0-references-arm-only-lbuild.md) (build)
- [lifetime.c: gcc -Og warns 'addr' may be used uninitialized, an -Og -Werror build stops](lifetime-c-maybe-uninitialized-addr-at-og.md) (build)
- [-mfloat-abi=hard: a call through a pointer to a variadic function passes doubles in d0/d1](hardfloat-indirect-variadic-call-uses-vfp.md) (every level (-mfloat-abi=hard only))
- [A stack-passed struct or `_Complex` parameter captured by a nested function is only partly copied into its frame home](nested-captured-stack-composite-param-partly-copied.md) (every level)
- [yasc: an integer constexpr with a floating initializer takes the float's bit pattern (constexpr int A = 1.0f is 1065353216)](yasc-constexpr-int-float-initializer-bits.md) (every level (front end; judged -O0, rerun -O1))
- [yasc: constexpr _Bool T = 5 defines T as 5](yasc-constexpr-bool-value-not-converted.md) (every level (front end; judged -O0, rerun -O1))
- [yasc: a constexpr int equal to INT_MIN becomes the macro -2147483648 of type long long](yasc-constexpr-int-min-macro-is-long-long.md) (every level (front end; judged -O0, rerun -O1))
- [yasc: constexpr _Float16 takes the integer path (int macro; 1.5f16 rejected by its float bits)](yasc-constexpr-float16-takes-integer-path.md) (every level (front end; judged -O0, rerun -O1))
- [yasc: constexpr unsigned _BitInt(4) X = 20 is accepted as the int 20 (range checked by storage bytes)](yasc-constexpr-bitint-range-by-storage-size.md) (every level (front end; judged -O0, rerun -O1))
- [yasc: constexpr int X = 0xffffffffffffffffULL is accepted as -1 (missing range diagnostic)](yasc-constexpr-signed-accepts-huge-unsigned.md) (every level (front end; judged -O0, rerun -O1))
- [yasc: a constexpr's macro is the text after the first `NAME =` on its line (a comment, the other constexpr-if arm); comments in the value are kept as tokens](yasc-constexpr-spelling-from-wrong-source-text.md) (every level (front end; judged -O0, rerun -O1))
- [Inline asm %Q0 / %R0 / %H0 (Arm 64-bit operand halves) are refused: invalid operand reference after %](inline-asm-arm-q-r-h-operand-modifiers-rejected.md) (every level (front end))
- [&(ca2) / &(*(ca+3)) of a const array in a static initializer is &ca0: the parenthesised operand is folded and the offset lost](paren-address-of-const-element-loses-offset.md) (every level)
- [A GNU range designator followed by another designator (`0 ... 3.b = v`) is rejected](range-designator-followed-by-designator-rejected.md) (every level)
- [yasc: a packed local struct with a pointer member is rejected; init_putz's byte-wise zeroing is taken as a null store](yasc-packed-local-zeroing-taken-as-null-store.md) (every level (front end, yasc only))
- [Instructions still share an orig_index when the orig_index-keyed side tables are filled (179 in tests/ir_tests at -O2)](orig-index-still-shared-at-codegen.md) (-O1 up, latent)
- [known_bits keeps "VAR holds &slot" after the VAR is written through memory/call/asm and folds *p from the old slot](known-bits-stale-var-addr-after-memory-write.md) (-O1 up)
- [known_bits keeps a slot's constant over a call when the slot's address escapes later in the loop body](known-bits-escape-later-in-loop-ignored-by-call.md) (-O1 up)
- [A local named like a yasc token alias's target captures the alias's calls](yasc-alias-target-shadowed-by-local.md) (every level)
- [A second yasc alias of a name with another meaning (other argument map, or an already defined function) is accepted and ignored](yasc-alias-redeclaration-silently-ignored.md) (every level (missing diagnostic))
- [A yasc alias whose target is a token alias links to an undefined symbol](yasc-alias-of-token-alias-undefined-symbol.md) (every level)
- [yasc: a module's import x; above its export section is not recorded when x was loaded by an #include](module-own-import-of-loaded-module-not-recorded.md) (every level (front end))
- [yasc: a module first loaded through a quiet ~ import never gives its dependencies' c_header macros to a later import](module-quiet-replay-skips-dependencies.md) (every level (front end))
- [yasc: a constant of another loaded module silently replaces a name imported by ':' or '*'](yasc-import-constant-overrides-listed-name.md) (every level (front end))
- [yasc: a name list of a module in an export block narrows a whole re-export of the same module](yasc-reexport-list-narrows-whole-reexport.md) (every level (front end, rejects valid code))
- [A yasc alias argument that lands in the target's `...` is not converted to the alias's parameter type](yasc-alias-variadic-arg-not-converted.md) (every level)
- [A yasc constexpr function evaluates a call argument twice when the call is (*f)() or split over lines](yasc-cfn-call-in-arg-evaluated-twice.md) (every level)
- [A yasc alias or constexpr call splits its arguments at a comma between ? and : (valid code rejected)](yasc-alias-call-splits-at-comma-in-conditional.md) (every level)
- [__builtin_*_overflow with a _BitInt(N) result checks overflow at the container width, not N](ovf-bitint-result-checked-at-container-width.md) (every level)
- [pure_via_sret: a pointer with one buffer-derived definition among others counts as the buffer (may-analysis used as must)](pure-via-sret-one-derived-def-marks-pointer.md) (-O1 up)
- [ra:redundant_cmp deletes a CMP and codegen then clobbers the surviving flags (flag-setting adds) before the SELECT that read them](redundant-cmp-deleted-flags-unprotected.md) (-O1 up)
- [ra_resolve_phis puts a SWITCH_TABLE edge's phi copies before the dispatch, clobbering a value other cases read](switch-table-phi-copy-lost.md) (-O1 up)
- [__builtin_fmin/fmax soft-float helper call binds to a user's static object or function named fmin/fmax](softcall-helper-binds-to-user-symbol.md) (every level)

- [The end-of-TU static GC erases a block-scope static marked used (linker-set entry made inside a function)](gc-drops-used-static-local.md) (-O1 up)
- [A struct copy split into int chunks is marked as a non-pointer write, so ssa:licm_field_ptr hoists a pointer load over it](struct-copy-int-chunks-marked-nonpointer-writes.md) (-O1 up)
- [vector_size after the declarator is ignored on a struct member](vector-size-after-declarator-ignored-on-member.md) (every level (front end; judged at -O0))
- [A full-width 64-bit bit-field in a packed struct is rejected (field width 64 not implemented)](packed-64-bit-full-width-bitfield-rejected.md) (every level (compile error))
- [A bad escape in a `.macro` body string is diagnosed where the macro is invoked, not where the body is written](asm-macro-body-string-bad-escape-diagnosed-at-invocation.md) (every level (integrated assembler; diagnostics))
- [`"a" L"b"` (narrow piece first) is rejected with "unhandled string literal merging"](narrow-first-wide-concat-rejected.md) (every level)
- [TCC_IR_SAVE writes two same-named block-scope statics as one object (static int c; twice)](tir-save-merges-same-named-statics.md) (debug tool (TCC_IR_SAVE), every level)
- [Unary - / + on a float vector or _Float16 is computed as 0 - x / 0 + x: signed zero is lost](neg-plus-float-vector-half-lose-signed-zero.md) (every level)
- [yasc cast<bits(T)> of a bit-field stores only the field's bits into the temporary and reads a whole T (stale stack)](yasc-bits-cast-of-bitfield-reads-stale-bytes.md) (-O0 and -O1 (bf.c), every level (fl.c))
- [yasc cast<enum(E)> accepts an unsigned value (~0u, ~0ull) that only wraps to a negative enumerator](yasc-enum-cast-check-unsigned-matches-negative-enumerator.md) (every level)
- [yasc: `return c ? a : b;` of two errors in a `!T` function is a normal exit with the error number as the value](yasc-ternary-of-errors-returned-as-success.md) (every level)
- [yasc: a :0 slice's terminator store check is lost when the right side indexes another :0 slice (single sentinel_note overwritten)](yasc-sentinel-store-check-lost-after-rhs-index.md) (every level)
- [ssa:sccp forwards a store past a write that is placed above it in the IR](sccp-store-forward-misses-write-placed-above-store.md) (-O1 up)
- [`cbz_emit` computes the CBZ/CBNZ i bit as `val >> 5` instead of `val >> 6`: offsets of 32 bytes or more encode wrong](cbz-emit-i-bit-shift-wrong.md) (every level)
- [x86_64 inline asm rejects the SSE register constraint `x`](inline-asm-x86-x-constraint-rejected.md) (every level)
- [layout_sections writes past d->phdr when a linker script alternates memory regions more often than it has regions](phdr-count-short-on-alternating-memory-regions.md) (every level (link step))
- [Code in a section the linker script does not name is placed in RAM; a direct call from .text fails with branch out of range](orphan-code-section-placed-in-ram-out-of-branch-range.md) (-O0, -O1 (at -O2 the call is gone))
- [A weak undefined function that is also called gets a PLT entry in a non-static executable: its address is non-zero and the call faults](weak-undefined-called-function-gets-plt-address.md) (every level (link step))
- [x86_64 -O2: with the 256-entry vector constant pool full, vx_const128's fallback uses xmm14 (VX_T1) and vx_mul8 loses its odd-lane products](vpool-full-mul8-clobbers-xmm14.md) (-O2 only (x86_64))
- [x86_64: UBFX; ZEXT; RETURNVALUE returns the unmasked input: the before-return peephole retargets the ZEXT after the UBFX wrote the old register](x86-ubfx-zext-return-retarget-stale-register.md) (-O1 up (x86_64))
- [x86_64: a signed int held in an XMM register converts to float/double as unsigned (movd zero-extends before a 64-bit cvtsi2ss/sd)](x86-int-in-xmm-itof-zero-extends.md) (-O1 up (x86_64))
- [x86_64 PIE link: R_X86_64_64 against an SHN_ABS symbol becomes R_X86_64_RELATIVE, so the loader adds the load base](x86-64-pie-relative-reloc-rebases-absolute-symbol.md) (every level (link time, x86_64))
- [A tentative re-declaration's `__attribute__((section(...)))` is ignored: the object keeps the first declaration's section](tentative-redecl-section-attr-ignored.md) (every level (front end))
- [The inline-asm prolog parks a permuted input on the stack as raw halfwords outside ot(): the register-content caches keep believing the popped register holds what an earlier operand load left there](asm-input-load-park-pop-outside-ot.md) (every level (no reproducer yet, found by reading))
- [-Wuninitialized reports `int x = (x = v, x + 1);`: a read after x was assigned in its own initializer](init-self-read-after-own-assignment.md) (every level (false diagnostic))
- [-Wlifetime: a parameter-chosen result returned through ?: is judged by the arm emitted last (missing error / false error)](sel-return-forwarded-checks-one-ternary-arm.md) (every level)
- [-Wlifetime: a copy or offset of a pointer that borrows from `c ? a : b` is not followed (use after free of the copy silent)](lifetime-copy-of-ternary-borrow-not-followed.md) (every level (IR check))
- [-Wconversion: `(a + b) + c` of unsigned char operands into unsigned char gets no warning (nested result keeps the operand width)](wconversion-nested-narrow-sum-keeps-operand-width.md) (every level (front end))
- [A float struct with an over-aligned member (padding) is passed as an HFA: the callee reads the padded member from the wrong offset (hard-float)](hfa-padded-aligned-member-passed-as-hfa.md) (every level (hard-float))
- [-Wlifetime: a store to e->arrj.b does not forget a checked e->arri.b (or arr1.b): possible null dereference not reported](lifetime-forget-aliases-ignores-index-paths.md) (every level)
- [asm_compute_constraints: non-early-clobber `"=b"` output clobbers the base register of an `"m"` memory input](asm-mem-base-clobbered-by-non-early-b-output.md) (-O1 up)
- [A local declared _Alignas(16) / aligned(16) is only 4-byte aligned: the frame never realigns past AAPCS 8 bytes](overaligned-local-slot-not-aligned.md) (every level)
- [yasc: a parameter array bound that is one global or enum constant name (`int aN`) is rejected as "'N' undeclared"](yasc-param-bound-constant-rejected-undeclared.md) (every level (front end))
- [-Wlifetime: `= undefined` declared at the start of a do-while body is not re-declared on the back edge, a read before any write is not reported; also a declaration at the start of a `switch` case, plain C -Wuninitialized included](ua-decl-not-reapplied-on-loop-back-edge.md) (every level (IR check))
- [-Wlifetime: a `?:` with an arm that points elsewhere is accepted into a `borrows(member)` member](lifetime-field-borrow-ternary-wrong-arm-accepted.md) (every level)
- [-Wtainted-format: a writable static char scanf format is read as its initial literal, so %s targets are missed](taint-scanf-writable-format-read-as-literal.md) (every level)
- [-Wtainted-format misses taint stored through a pointer moved back by a variable index (tl_add lb assumes index >= 0)](taint-negative-index.md) (every level)
- [-Wtainted-format: a callee that reassigns its own pointer parameter taints the caller's buffer (false warning)](taint-param-reassign-leaks-to-caller.md) (every level)
- [-Wtainted-format: a callee that overwrites a member or global with a safe value does not clear the caller's taint (false warning)](taint-callee-overwrite-does-not-kill-caller-fact.md) (every level)
- [-Wtainted-format misses a flow through a long call chain: tu_solve stops after 64 rounds and reports from unconverged summaries](taint-solve-round-cap.md) (every level (-O0 from a 66-function chain, -O1 up from ~100))
- [A yasc constexpr spelled `e+1` (name ending in e/E/p/P, then a sign and a digit) is taken for a pp-number and not parenthesized: `k * X` gives 5, not 6](yasc-constexpr-name-e-plus-digit-not-parenthesized.md) (every level)
- [yasc: borrows(p) naming the 28th or a later parameter is dropped silently: -Wlifetime misses a use after free](yasc-borrows-source-past-27th-param-dropped.md) (every level (front end))
- [-Wlifetime: &s.q given to an owned out-parameter writes every owned item of s: false leak of s.p](lifetime-out-param-member-address-writes-every-item.md) (every level)
- [-Wlifetime: &y given to an inlined callee's owned out-parameter is a false 'address goes where it may be written' error at -O1 up](lifetime-inlined-out-param-address-untracked.md) (-O1 up)
- [-Wtainted-format misses a format copied by strcpy/strncpy/stpcpy/strncat/memmove: the call is redirected to a __tcc_* helper and the copy row is lost](taint-copy-lost-on-tcc-string-helper-redirect.md) (every level)
- [yasc error.NAME of a parenthesized number macro is rejected ('error name expected') in a replayed function body](yasc-error-name-parenthesized-macro-rejected-in-saved-body.md) (-O1 up (and -O0 in a static inline body))
- [ts_type truncates a function type at 255 characters, so distinct pointer types share a -Wtainted-format shape (false warning)](typesig-shape-truncated.md) (every level (-O0 too))
- [-fsanitize=bounds: array parameters of one typedef share a bound, so ai is checked against b's start (false trap)](ubsan-param-bound-shared-typedef-ref.md) (every level)

- [-ffortify at -O0: a call of the program's own `sprintf`, defined after the call, is rewritten to __tcc_sprintf_chk and aborts](fortify-own-sprintf-defined-after-call-fortified.md) (-O0 only)
- [A static named only by a yasc default argument is dropped by -fdrop-unused-statics: undefined symbol at -O1 and up](yasc-default-arg-static-target-pruned.md) (-O1 up)
- [-ffp-offset-cache reuses a callee-saved register that no longer holds the frame address (never invalidated at joins or writes)](fp-offset-cache-stale-register-after-join.md) (-O1 up (only with -ffp-offset-cache))
- [-Wlifetime: a call result that borrows(a, b) from two different owned arguments is not followed (use after free silent)](lifetime-borrows-two-owners-result-not-followed.md) (every level)
- [Linking more than 256 members of an archive with <= 2048 symbols hangs: loaded_members open-addressing table never grows](alacarte-loaded-members-table-full-hang.md) (every level (linker, host side))
- [-Wimplicit-fallthrough: a second comment cut by the 8192-byte I/O buffer end loses the fall-through mark (false warning)](ft-label-after-split-comment-at-buffer-end.md) (every level (-O0 included; preprocessor))
- [In a struct with a VLA member, every bit-field adds a whole storage unit to the runtime member offsets and sizeof](vla-struct-bitfields-each-add-a-unit-at-runtime.md) (every level)
- [sizeof of a union with a VLA member adds the member's runtime size to the fixed size instead of taking the largest](vla-union-sizeof-adds-vla-members-to-fixed-size.md) (every level)
- [The operand token hash ignores the value of imaginary constants: -Wsizeof-pointer-memaccess calls `sizeof(q...2i)` the same expression as `q...1i`](tokfp-imaginary-constants-not-hashed.md) (every level (front end))
- [-Wtautological-compare misses `n + __real__ z == n + __real__ z` (a __real__/__imag__/__extension__ operand after a binary operator)](self-comparison-missed-after-real-imag-extension.md) (every level (front end))
- [A system header's macro in an unsized array's initializer is not quiet: the alloc-1 replay of the saved initializer (init/alloc.c:750) is not asked for its ranges by pp_sys_tok](sys-array-init-size-pass-loud.md) (local array: every level; file-scope static: -O0 only (-O1 up defers it via -fdrop-unused-statics and replays an alloc-2 view))
- [`int (*q)m`: row-size slot read but never written in frontend IR; pointer-to-VLA parameter miscompiles at -O0 (func_vla_arg / func_vla_arg_code)](vla-pointer-param-row-size-slot-never-written.md) (-O2, clang ASan+UBSan (correct)
- [unsigned_pred(0x80000000u,3) returns 3 at -O0; no optimizer pass implicated, code-gen path not shown](unsigned-cmp-codegen-ignores-u-suffix.md) (-O1 up)
- [TCC_IR_SAVE writes the typedef name of an anonymous enum inside a function-pointer (or array of them) declaration: the saved file does not load](tir-save-enum-typedef-in-function-pointer-type.md) (every level (-O0, -O1, -O2, -Os saves))
- [TCC_IR_SAVE writes a const table of addresses as zero bytes: the IR file compiled back loads from address 0](tir-init-address-table-written-as-zero.md) (-O1 up (IR file round trip))
- [-fsanitize=null: `&*p` with a null p (no access) traps at run time](ubsan-null-check-on-address-of-deref.md) (every level)
- [x86_64: @min/@max on long double call fmin/fmax with x87 arguments: the result is garbage (NaN)](x86-64-at-min-long-double-calls-fmin.md) (every level (x86_64))
- [x86_64 asm rejects `(,%reg,scale)` (index only, no displacement): "bad expression syntax ,"](x86-asm-index-only-no-disp-rejected.md) (every level)
- [x86_64: `register long v asm("r12")` (no `%`) is silently ignored; the asm operand is not put in r12](x86-register-asm-name-without-percent-ignored.md) (every level)
- [cast<ptr(T *)> of an _Alignas array member is rejected unless -Wcast-align is on](yasc-cast-align-member-needs-wcast-align.md) (every level (front end))
- [yasc cast: adding const to an array pointee's element (`char (*)4` to `const char (*)4`) demands unsafe_cast<qual>](yasc-cast-qual-change-array-level-demands-qual.md) (every level (front end))
- [yasc cast: cast<as> accepts a pointer-to-array whose length changes (`int (*)3` to `int (*)4`), no ptr demanded](yasc-cast-as-accepts-array-length-change.md) (every level (front end))
- [yasc: assigning to an error-union variable as a statement is rejected as "an error union is discarded"](yasc-errunion-assignment-statement-rejected-as-discard.md) (every level)
- [yasc: storing an int into a !int warns "conversion to 'unsigned long long' from 'int' may change the sign"](yasc-errunion-store-int-warns-sign-conversion-to-u64.md) (every level)
- [-fmodule-header: an error in an exported piece names the next declaration's line; in the export block's last piece a false "the export block has no closing '}'" follows](module-header-piece-error-next-line-and-false-no-closing-brace.md) (every level (front end diagnostic))
- [error recovery applies the error's loop/switch context to every resumed level: lost break/continue/case errors, false "too many 'default'"](recover-resume-loop-switch-context-on-every-level.md) (every level)
- [an error in an unsized local array initializer loses the following errors (at -O0 also the next function's)](recover-unsized-array-init-error-loses-later-errors.md) (every level (-O0 loses more))
- [x86_64 asm: "+m"(*p) with p in a clobbered register is refused ("could not be satisfied") when the free registers hold live values](x86-asm-mem-operand-address-reg-refused-when-free-regs-hold-live-values.md) (-O0 (rw4.c); -O1 up with more live values (rw1.c))
- [#pragma comment(option, "-mfloat-abi=soft") in a hard-float build: float ops become __aeabi calls the allocator does not model](pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md) (every level)
- [Link without -T (x86_64): a variable named end is overwritten by the layout end, references to end/__bss_start fail with undefined symbol](link-without-script-boundary-symbols-end-bss-start.md) (every level (link step))
- [A nested function reads a parent VLA's hidden size slot from its own frame (sizeof garbage, 2-D indexing faults)](nested-sizeof-parent-vla-garbage.md) (-O0 (a1.c also -O1))
- [A file-scope tentative definition of an incomplete struct or unsized array gets no storage: undefined symbol at link](tentative-incomplete-object-never-defined.md) (every level)
- [yasc export: a struct member or parameter named like a private typedef or enumerator is refused as a use of it](module-export-private-name-as-member-or-param-rejected.md) (every level (compile error))
- [-fmodule-header: a function's __nonnull__ lands on the last declarator of a declaration list (a variable) and the function loses it](module-header-nonnull-on-wrong-declarator-in-list.md) (every level (header text))
- [-fmodule-header: the const? _Generic twin of an `in` parameter says `const char const *`](module-header-qconst-twin-duplicate-const.md) (every level (header text))
- [ssa:vrp sv_apply_edge back-propagates `*p == K` into the pointer phi p, pinning the pointer to K](vrp-edge-deref-compare-pins-pointer-phi.md) (-O1 up)
- [A float HFA argument read from a member of a packed struct is loaded with VLDR (hard float): unaligned fault at every level](hfa-packed-member-arg-vldr-unaligned.md) (every level)
- [yasc: `(* __attribute__((x)) name)` is named `__attribute__`, so an umbrella re-exporting name drops it from its C header](yasc-paren-declared-returns-attribute-keyword.md) (every level (header text))
- [yasc: `?` of a nullable pointer typedef in a `constexpr if` arm leaks into the module's C header](yasc-cif-typedef-nullable-pointer-in-c-header.md) (every level)
- [A GNU union cast's lvalue is a temp slot the next union cast in the same expression reuses: the first result is overwritten](unary-union-cast-temp-slot-reuse-overwrites-live-result.md) (-O0)
- [x86_64-tcc: load_address has no CHAIN_REL case, so a nested function passing a captured struct by value or using a captured long double fails to compile](x86-64-nested-fn-captured-aggregate-not-implemented.md) (every level (x86_64))
- [x86_64 inline asm: `movq $0xffffffff, %reg` loads -1 (immediate in 2^31,2^32) stays IM32, sign-extended)](x86-asm-imm-u32-range-sign-extended-in-64bit-op.md) (every level)
- [x86_64 inline asm rejects a displacement starting with a parenthesised subexpression: `(2)+4(%1)`](x86-asm-paren-disp-expression-rejected.md) (every level)
- [goto to a grandparent's __label__ from a doubly nested function is rejected: "label used but not defined"](nested-goto-from-depth2-nested-fn-label-undefined.md) (every level)

- [-Wdangling-pointer: a pointer to a block-scope scalar used after its block is not reported](dangling-block-scope-scalar-not-checked.md) (every level)
- [error inside parens within an initializer brace, ';' missing: recovery skips past the function's end (false 'declaration expected', lost errors)](recover-next-declarator-paren-before-brace-low.md) (every level (front end; -O0 false errors + lost later function error, -O1 up loses the next statement's error))
- [After an error inside a `for (int i...)` body, error recovery keeps `i` declared after the loop: `'i' undeclared` is lost](recover-resume-for-scope-leaks.md) (every level (front end))
- ["label 'x' used but not defined" is reported at the function's closing brace, not at the `goto`](undefined-label-error-reported-at-function-end.md) (every level (front end))
- [The .rodata template of a large local array drops the side effect of a constant-valued element (`({ g = k; 5; })`)](template-probe-drops-statement-expr-side-effect.md) (every level)
- [A cross-region `bl sym+N` is redirected to a range veneer that ignores the addend: the branch lands inside the veneer](range-veneer-drops-branch-addend.md) (every level (linker))
- [ARM inline asm refuses `vmov.f32 sN, #imm` and `vmov Rt, Rt2, Sm, Sm1` / `vmov Sm, Sm1, Rt, Rt2`](thumb-asm-vmov-immediate-and-two-single-forms-rejected.md) (every level (compile error))
- [`yasc_maybe` alone on a non-pointer struct member is reported as "yasc_view on '...', which is not a pointer"](yasc-maybe-on-non-pointer-member-warns-yasc-view.md) (every level (front end, diagnostic text))
- [strlen of a frame buffer folds although a pointer to a higher element of the same array (buf+8) writes it](strlen-fold-ignores-frame-addr-above-range.md) (-O1 up)
- [yasc default argument on a function returning a function pointer is refused (own_functype names the returned type's list)](yasc-default-arg-rejected-on-fn-returning-fnptr.md) (every level (compile error))
- [-Wdangling-pointer: a block-local address stored in a struct member, array element, global or through &q is not followed](dangling-block-address-stored-in-memory-not-followed.md) (every level)
- [-Wdangling-pointer: a block-local address that passes through ?: (a temp set in two blocks) is not followed](dangling-block-address-through-ternary-temp-not-followed.md) (every level)
- [-Wreturn-local-addr: `if (p == &z)` clears p's frame address although p holds another local's](dp-compare-clears-on-any-frame-address.md) (every level)
- [-Wdangling-pointer: `*pp = &x; *pp = 0;` is still reported as stored through 'pp'](dp-store-through-param-not-cleared.md) (every level)
- [-Wdangling-pointer: a frame address stored through a copy of a pointer parameter, or into `garri`, is not reported](dp-store-through-indexed-global-or-copy-missed.md) (every level)
- [-Wreturn-local-addr: `g = &x; p = g; g = 0; return p;` is not reported (a read of a followed global gives no state)](dp-load-of-followed-global-not-followed.md) (every level)
- [-Wlifetime: drop parameter's members freed through a local alias, or a ?-drop parameter on its null path, are reported "not freed"](lifetime-drop-param-alias-or-null-path-false-not-freed.md) (every level)
- [-Wlifetime: a drop parameter's owned member inside a nested struct (o->in.aux) is not checked at return](lifetime-nested-drop-member-not-checked.md) (every level)
- [-Wlifetime: an out pointer parameter copied into a local (or &x taken) is silently no longer checked for 'not written'](lifetime-out-param-copy-silences-not-written.md) (every level)
- [-Wlifetime: a parameter's owned member freed by a variable index (free(bsi.buf)) is not reported at return; bs1.buf is](lifetime-param-member-by-variable-index-freed-not-reported.md) (every level)
- [-Wlifetime: the 33rd and later checked `struct T * view` parameters get no member check, silently](lifetime-selfp-cap-32-silent.md) (every level (-O0 included; a missing diagnostic))
- [-Wlifetime: a restrict view defined by an ADD (r = buf + i, r = r + 1, r++, r += 1) is silently not checked](restrict-view-defined-by-add-not-checked.md) (every level)
- [-Wlifetime: r = s.a (restrict view of one member) makes a write to another member s.b an error](restrict-member-borrow-whole-object-false-error.md) (every level)
- [yasc module: with -o /name.o the interface path becomes the object's own path; no .ymi is written](module-interface-path-for-output-in-root-dir-is-object-path.md) (every level (front end))
- [Assembler `.long 2f - 1f` / `end - start` with a label defined later is refused: invalid operation with label](asm-forward-label-difference-rejected.md) (every level (assembler))
- [A lone CR is not a line break: a // comment swallows the next line, __LINE__ is low](lone-cr-not-a-line-break.md) (every level)
- [yasc: a line splice between `*@` and `(`, or `?` and `out`, is rejected (yasc_glue peeks raw bytes)](yasc-glue-line-splice-in-peeked-word.md) (every level (front end, rejects-valid))
- [Cortex-M23 (armv8-m.base) / armv6-m: a&b, a<<b, a*b (-O0) and a/b, a*3 (every level) stop with thop_emit: no variant matched](armv8m-base-v6m-codegen-refuses-basic-int-ops.md) (-O0 for and/lsl/mul, every level for sdiv and mul-by-3)
- [-Wtainted-format: a shadowing block-scope struct tag prints like the file-scope one (ts_type), so a call through a pointer is joined with an unrelated function: false warning](taint-shape-shadowed-struct-tag-false-warning.md) (every level)
- [-Wtainted-format: int (*) / int (*)n and int (*)3 parameters give different call shapes, so a call through a compatible pointer misses the warning](taint-shape-array-dimension-missed-warning.md) (every level)
- [x86_64 inline asm: a block-scope static as "m" operand is undefined at link, or reads a same-named global](x86-64-asm-block-scope-static-operand-binds-file-scope-name.md) (every level)
- [x86_64 PIE: R_X86_64_32/32S emitted as an 8-byte R_X86_64_RELATIVE that overwrites the next 4 bytes](x86-64-pie-32bit-reloc-written-as-8-byte-relative.md) (every level)
- [x86_64 asm: movabs / movabsq is an unknown opcode](x86-asm-movabs-mnemonic-unknown.md) (every level)
- [yasc cast<bits(T)> of a struct lvalue re-types the place as T: a 1-aligned (packed) place is loaded with ldrd/vldr and faults](yasc-bits-cast-lvalue-struct-misaligned-load.md) (every level)
- [yasc slice index: a 64-bit index is cut to 32 bits before the bounds check (no trap)](yasc-slice-index-64bit-index-truncated.md) (every level)
- [-Wimplicit-fallthrough: a whole I/O buffer of blanks between the fall-through comment and case loses the mark (false warning)](ft-pending-dropped-on-blank-buffer.md) (every level (preprocessor))
- [yasc: slicing in a static initializer skips every bounds and terminator check](yasc-static-slice-init-bounds-unchecked.md) (every level (front end, missing diagnostic))
- [IR-file loader cuts the `.init` (and `.written`) object name to 255 characters and refuses the file](tir-read-directive-name-buffer-256.md) (every level (IR loader, debug tool))
- [-Wformat accepts printf length modifiers, flags and precision the conversion does not take (%hs, %lp, %#s, %.c, %--d ...)](format-printf-length-flag-precision-validity-unchecked.md) (every level (front end))
- [-Wreturn-local-addr / -Wdangling-pointer: a pointer variable copied, cast or offset from one holding a local's address is not followed](dp-var-copy-not-followed.md) (every level)
- [-Wreturn-local-addr: `int *p = k ? &x : &y; return p;` (a ?: temp set in two blocks) is not reported](dp-ternary-merge-into-var-not-followed.md) (every level)
- [-Wreturn-local-addr: a local's address stored in a struct member and returned from there (`s.p = &x; return s.p;`) is not reported](dp-frame-address-in-local-memory-not-followed.md) (every level)
- [`__builtin_memset/strchr/...` pass arguments unconverted: a `long long` shifts the later ones](string-builtin-args-not-converted.md) (every level)
- [A folded math builtin or a constant-evaluated inline call drops the side effects of its arguments (`sqrt((n++, 4.0))`)](folded-call-drops-argument-side-effects.md) (every level (inline functions: -O1 up))
- [`-freverse-funcargs` loses the imaginary part of a constant `_Complex double` argument](reverse-funcargs-complex-const-arg.md) (every level, with -freverse-funcargs)
- [`long long` to `__bf16` rounds twice (through `double`), constant and run time](int64-to-bf16-rounds-twice.md) (every level)
- [`enum __attribute__((mode(QI))) E {...}` does not change the enum type: `sizeof(enum E)` stays 4](enum-mode-attribute-before-tag-ignored.md) (every level)
- [A pointer to an `aligned(N)` typedef is itself aligned to N in a struct](typedef-aligned-applies-to-pointer.md) (every level)
- [`__typeof__(A)` of an `aligned(N)` typedef loses the alignment](typeof-typedef-loses-alignment.md) (every level)
- [yasc: `!T` is silently `!T`, and `!T` is silently `T`](yasc-errunion-slice-prefixes-drop-each-other.md) (every level (front end, accepts invalid))
- [`.set lbl, func + N` gives `lbl` one byte too far when `func` is a Thumb function](asm-set-thumb-function-symbol-off-by-one.md) (every level)
- [`.ifc` and `.ifnc` are refused: their string comparison is not evaluated, only their nesting is counted](asm-ifc-ifnc-string-comparison-not-evaluated.md) (every level)
- [A `\arg` at the start of a `.macro` body line is not substituted](asm-macro-arg-at-line-start-not-substituted.md) (every level)
- [`__builtin_*_overflow_p` with a bit-field third argument checks the wrong bits or the wrong width](ovf-p-bitfield-third-argument-wrong-bits.md) (every level)
- [A comment after a yasc word/attribute alias that says `alias NAME` replaces the alias's target](yasc-alias-comment-read-as-target.md) (every level)
- [A yasc `alias` that drops the target's `?` is accepted, and importers dereference the null result unchecked](yasc-alias-drops-nullability-for-importers.md) (every level (missing diagnostic))
- [The C header macro of an alias of an `__asm__`-named function calls the linker name, which C does not declare](yasc-alias-c-header-calls-asm-label.md) (front end)
- [The C header macro of a builtin alias casts to a type that contains `view`: C cannot compile it](yasc-alias-c-header-cast-has-view.md) (front end)
- [The C header macro of an alias whose parameter has the target's name replaces the callee (`#define f(sub) sub(sub)`)](yasc-alias-c-header-param-named-like-target.md) (front end)
- [-Wlifetime: a pointer read through a view is followed only into a temp: `n = s->name; g = n;` and `g = id(s->name)` are silent](view-escape-loaded-pointer-followed-into-temp-only.md) (every level)
- [-Wlifetime: a view stored into `tabi`, `gp->name` or `s->next->name` is not reported](view-escape-store-through-global-or-loaded-pointer-not-reported.md) (every level)
- [-Wlifetime: a return on one path hides a global view of a pointer freed on another](view-escape-move-on-one-path-hides-stored-view.md) (every level)
- [-Wlifetime view escape: past 30 owned variables, 27 parameters, 16 member entries or 8 copy rounds the check stops silently](view-escape-limits-silent.md) (every level)
- [-Wlifetime: a view copied to a variable whose address is taken is not followed, and not said](view-escape-address-taken-copy-not-followed.md) (every level)
- [-Wlifetime: &x of an `= undefined` variable given to an inlined callee's in/inout parameter is not reported at -O1 up](yasc-undefined-address-to-inlined-in-param-not-reported.md) (-O1 up)
- [(p->d)i on a trailing array member is bounds-checked although p->di is not](paren-flexible-member-subscript-bounds-checked.md) (every level)
- [The importer's `#pragma pack` re-lays out an imported module's structs: member offsets differ from the module's own compile](module-import-under-pragma-pack-changes-layout.md) (every level (front end))
- [A VLA with an empty initializer `= {}` is refused](vla-empty-initializer-rejected.md) (every level)
- [yasc: a variable named `inout` cannot start a statement or follow `(`](yasc-inout-name-read-as-qualifier.md) (every level)
- [A label in a statement expression of an initializer parsed twice (template probe, size pass) gives "duplicate label"](initializer-statement-expr-label-duplicate.md) (every level)
- [Universal character names in identifiers are rejected (`stray \`)](pp-ucn-in-identifier-rejected.md) (every level)


## Open reports — found by the formal checks (2026-12-02)

Wrong code in correct C unless it says otherwise; see [../ir_checks.md](../ir_checks.md) and
[../plans/formal_checks.md](../plans/formal_checks.md).
Alarms not explained yet: [queue_gcc_dg.md](queue_gcc_dg.md).

- [Out-of-SSA VAR coalescing does not count a PARAM's read at its CALL](out-of-ssa-var-coalescing-misses-deferred-param.md) (suspected, -O1 up)
- [Flat fusion ADD `#imm` interposers take `*(int *)ADDR` for the offset](flat-fusion-add-imm-takes-dereferenced-constant.md) (unconfirmed, found by reading)
- [global_init folds a static to its initialiser although a block-scope `extern` of it is written](global-init-ignores-write-through-block-extern.md) (-O1 up, plain C)
- [invariant_global_load_hoist reuses a value over a store through an alias or asm label](iglh-ignores-alias-symbol.md) (-O1 up)
- [param_nocapture: bits numbered by PARAM vreg, read by argument index](nocapture-param-bit-is-vreg-position.md) (-O1 up)
- [param_home_fwd forwards a parameter word over an indexed write through a derived pointer](param-home-fwd-ignores-derived-pointer-store.md) (-O1 up)
- [global_sl_fwd forwards a store over a write through an `alias` of the variable](global-sl-fwd-ignores-alias-symbol.md) (-O1 up)
- [sret_nrvo merges two live objects whose addresses are compared](sret-nrvo-merged-objects-compare-equal.md) (-O1 up)
- [The write summary claims bytes that a function reads first or never writes: the caller's initialisation goes](func-write-summary-misses-reads-and-rewrites.md) (-O1 up, plain C)
- [SSA: no phi in the entry block when it is a loop header](cfg-entry-loop-header-misses-phi.md) (-O1 up)
- [ssa:load_cse keeps a global's value over a store through another symbol of the object](load-cse-ignores-alias-symbol.md) (-O1 up; plain C with block-scope `extern`)
- [ssa:load_cse takes `(&a[i] - base) + dst` for an address inside `a`](load-cse-confines-address-difference-to-symbol.md) (-O1 up)
- [ssa:load_cse forwards a narrow constant without the load's extension](load-cse-narrow-constant-ignores-load-sign.md) (-O1 up)
- [ssa:loop_const_sim computes 0 for a loop that adds conditionally](loop-const-sim-rotated-conditional-sum.md) (-O2, -Os)
- [ssa:licm: the entry jump of an outer loop skips what was hoisted out of the inner one](licm-retarget-skips-inner-preheader.md) (-O1 up)
- [licm takes a label along with the instruction it hoists (`goto *p`, `asm goto`)](licm-hoist-moves-label.md) (-O1 up)
- [ssa:dead_loop (proven and rotated arm) and useless_function_body delete endless loops](dead-loop-endless-loops-proven-and-rotated-arm.md) (-O1 up)
- [ssa:dead_loop: a debug message without a flag, a block number compared with an instruction number](dead-loop-guarded-leftovers.md) (no wrong code known)
- [Memory SSA: the phi of the entry block has no operand for the function's entry](mem-ssa-entry-block-phi-misses-entry.md) (only with `TCC_MEM_SSA_FWD=1`)
- [redundant_loop_check: the loop's guard decides a compare it does not dominate](redundant-loop-check-guard-does-not-dominate.md) (-O1 up)
- [licm hoists a global's load over a store through an alias or asm label](licm-global-load-ignores-alias-symbol.md) (-O1 up)
- [ub_only_body_elide empties a function undefined on one path only](ub-only-body-elide-one-path.md) (-O2, -Os)
- [The frame loses an array named only by its end (frame_relayout, min_stack_ref), `sp = &stack[N]`](frame-relayout-drops-array-named-by-its-end.md) (-O1 up)
- [Complex multiplication: the result's slot is an operand's slot](complex-mul-result-overwrites-operand.md) (every level, -O0 included)
- [stack_addr_cse replaces a later `&a[k]` by an earlier one that does not dominate it or is redefined on a back edge](stack-addr-cse-ignores-control-flow.md) (-O1 up, plain C)
- [__builtin_dynamic_object_size of a `const` pointer from `malloc(n)` reads the later `n` in a loop body](dy-objsize-const-ptr-loop-back-edge.md) (every level, -O0 included)
- [mem-SSA load forwarding steps over a store through a second block-scope `extern` of the same variable](mem-ssa-fwd-ignores-block-extern.md) (-O1 up, only with `TCC_MEM_SSA_FWD`)
- [tu_no_readers: a read through a pointer vreg with two different definitions is no read of the static, its stores are removed](static-read-through-poisoned-vreg.md) (-O1 up, plain C)
- [tcc_ir_mem_ssa_load_fwd forwards a store over a store through an `alias` of the variable](mem-ssa-fwd-ignores-alias-symbol.md) (only with `TCC_MEM_SSA_FWD=1`)
- [local_only_body_elide deletes a store through a pointer that may also be a parameter](local-only-body-elide-coalesced-phi.md) (-O2, -Os)
- [Constant complex cast to an integer / _Bool type writes the wrong CValue field](complex-const-cast-to-integer-type-wrong.md) (every level, -O0 included)
- [ssa:gvn counts a pointee write through a PARAM as a write to its own cell](gvn-param-mutated-counts-pointee-writes.md) (missed optimisation)
- [A struct-typed operand stores its symref/ctype/I64 pool index in 16 bits: past 65535 entries it names the wrong symbol](struct-operand-pool-index-16bit.md) (every level, -O0 included)
- [A written 64-bit parameter is moved into r0:r1 before the earlier parameter in r0 is last read](wide-param-home-overlaps-live-param.md) (-O1 up)
- [cmp_expr_fold: `g + 1` before and after a call that changes the global `g` is taken for equal](global-reload-add-fold.md) (-O1 up)
- [known_bits forwards a stored constant over a call that gets `&a[3] - k` in a VAR](known-bits-var-address-lost-over-call.md) (-O1 up)
- [global_init folds a const pointer to `&target` by name; a parameter of the same name is found instead](global-init-param-shadows-reloc-target.md) (-O1 up)
- [local_addrof_const_fold: a narrower store through &x is taken as a store of the whole variable](narrow-store-addrof-fold.md) (-O1 up)
- [local_addrof_const_fold: reads after a later redefinition of x are still replaced by the constant stored through &x](redefined-var-addrof-fold.md) (-O1 up)
- [ssa:memmove_global_fwd deletes a struct copy that a loop reads again through the slot, before the copy](memmove-fwd-ignores-loop-reads-before-copy.md) (-O1 up)
- [`&&L != &&M` is 0: dce drops the unreachable block of an address-taken label](label-addresses-of-dropped-blocks-compare-equal.md) (-O1 up, low)
- [param_addrof_const_fold treats a narrow store through &p as a store of the whole parameter](param-addrof-fold-narrow-store.md) (-O1 up)
- [sret_nrvo builds an over-aligned local in the caller's buffer, which has only the return type's alignment](nrvo-overaligned-local-loses-alignment.md) (-O1 up)
- [A designated-initializer store through an anonymous-union member is alias-marked, against the union_member contract](anon-union-designator-store-not-marked-union.md) (latent; not a miscompile today)
- [known_bits folds a `CMP;JUMPIF` on stack-slot known bits that survive a label only `goto *p` reaches](known-bits-ignores-computed-goto-label.md) (-O1 up)
- [SIGSEGV of the compiler on six gcc.dg files](crashes-on-gcc-dg.md)
- [A view of a local whose block has ended is accepted](yasc-view-of-ended-block-accepted.md)
- [-Wlifetime: `*r` of `inout char *?owned *r` is not followed](yasc-owned-target-of-parameter-not-followed.md) (double frees accepted)
- [-Wlifetime: a move of a member forgets null](yasc-null-forgotten-by-move-of-member.md) (false positive)
- [-Wlifetime: a borrowing call's result is not followed when the argument is itself a borrow](borrow-chain-call.md) (false negative)
- [-Wlifetime: a view stored in a local struct's member does not borrow from the owner](borrow-into-local-struct-member.md) (false negative)
- [-Wlifetime: use after a `drop` call says "freed" at -O0 and "moved" at -O1 and up (static inline callee)](inline-drop-message-differs.md) (message differs by -O)
- [-Wparam-access: "'p' is inout, but 'f' writes nothing through it" when the write goes through `q = p + k`](paramaccess-offset-local-write.md) (false positive)
- [-Wlifetime: past 1024 cross-block temps in one function, a view's borrow is silently not followed](lifetime-global-temp-cap-silent.md) (false negative)
- [-Wlifetime: a correct function with correlated conditions gets "may be used after it was moved" once it has ~4100 blocks](lifetime-context-budget-false-positive.md) (false positive)
- [-Wlifetime: owned members of local structs beyond the 64th in a function are silently not checked](lifetime-owned-member-slots-cap-64.md) (false negative)
- [-Wlifetime slot check: a ternary of two locals' addresses is followed as neither (and as one in the prepass)](slot-ternary-address-join.md) (false positive and false negative)
- [-Wlifetime slot check: `return`, `break`, `goto` out of a block do not report the block's owned members](slot-return-in-block-leak-missed.md) (false negative)
- [-Wlifetime slot check: a local's address copied to a variable or stored: not followed, and not said](slot-address-to-variable-unfollowed.md) (false negative)
- [-Wlifetime slot check: a local struct moved out by value (return, `*r = b`, by-value argument) is reported as leaking](slot-struct-move-out-leak.md) (false positive)
- [-Wlifetime: an owned local returned, stored or handed on after one of its owned members was freed is accepted](owned-local-returned-with-freed-member.md) (false negative)
- [-Wtainted-format misses a tainted format passed as the 8th or later parameter](taint-param-past-7.md) (false negative)
- [-Wtainted-format misses a pointer local filled through its own address (char **q = &p; *q = getenv(..))](taint-addr-of-pointer-local.md) (false negative)
- [-Wtainted-format: struct returned by value loses taint at -O0 but not at -O1 (sret pointer lives in a frame slot)](taint-sret-copy-o0.md) (differs by -O)
- [ssa_opt_run_gens calls only the first generator of each opcode: `arm_mul_to_shl` and `arm_mla_accum_add_imm` never run](ssa-run-gens-second-generator-per-opcode-never-runs.md) (missed optimisation)
- [`_Thread_local` / `thread_local` is not implemented](thread-local-not-implemented.md) (rejects correct code)
- [yasc: a member's non-null fact is lost when the callee that re-checks it is inlined](yasc-null-fact-lost-after-inlined-null-check.md) (false positive)
- [ra:fwd_diamond NOPs a pointer copy on one arm of a loop diamond; the store through the pointer goes nowhere](post-ra-forward-diamond-drops-live-pointer-copy.md) (-O2, -Os, plain C)
- [An auto-inlined body that calls `__builtin_alloca` allocates in the caller's frame, which then grows with every call or scope exit](inline-alloca-body-in-caller-frame.md) (-O2, -Os, plain C)
- [x86_64 `ra_lp64_widen_addresses` widens an `int` that holds an address truncated to 32 bits](lp64-widen-addresses-widens-narrowed-int.md) (x86_64 -O1, -O2, -Os, plain C)
- [noreturn_collapse marks the function type Sym noreturn: every call through a type taken from that function loses its code after the call](noreturn-collapse-publishes-noreturn-on-shared-function-type.md) (-O1, -O2, -Os, plain C)
- [param_copy_alias renames a struct operand onto a local source below -32768: the 16-bit offset wraps](pca-local-source-rename-truncates-struct-offset.md) (-O1, -O2, -Os, plain C)
- [lexpand's first ASSIGN coalesces away the definition of a vreg another vstack entry still reads](lexpand-coalesce-destroys-shared-vreg.md) (every level, -O0 included, `__builtin_mul_overflow`)
- [`-o /dev/null` with a module header](module-interface-written-next-to-dev-null.md) (rejects correct code)
- [a failed `import m` makes each later `import m` a false "import cycle" error](module-failed-import-reported-as-cycle.md) (diagnostics, yasc modules)
- [`va_start(ap, expr)` evaluates `expr`, which C23 says is not evaluated](va-start-extra-arguments-evaluated.md) (side effects, every level)
- [a tagged compile-error test passes when the compiler crashes after the expected diagnostic](tagged-compile-error-tests-ignore-compiler-crash.md) (test harness)
- [A 64-bit inline-asm input operand that is a value, not a constant, has only its low word loaded](asm-input-int64-register-value-loses-high-word.md) (-O0 up, inline asm; left open by the fix above)
- [yasc method symbol `TAG__NAME` cut at 511 characters: two long-named methods collide](yasc-method-symbol-truncated-at-511.md) (rejects valid code, yasc)
- [`__rodata_relative` pointer to a const tentative object fails at link](rodata-rel-const-tentative-in-bss.md) (rejects valid code, link)
- [UBSan runtime report line cut at 255 characters (long source paths)](ubsan-report-line-cut-at-255-chars.md) (runtime library, wrong diagnostic text)
- [The address-of-label expansion route does not refuse `_Complex`: a complex return loses its imaginary part, a complex parameter crashes codegen](inline-label-addr-complex-sig-not-refused.md) (-O1, -O2, -Os, plain C)
- [`asm_int_expr` narrows every directive operand to `int`: sizes and counts above 32 bits are silently truncated](asm-int-expr-truncates-sizes-and-counts.md) (every level, integrated asm)
- [`yasc_export_capture` mistakes exported compound literal initializers and `enum : __typeof__(...)` for function bodies](yasc-export-capture-compound-literal-and-enum-typeof.md) (every level (rejects valid yasc))
- [`ssa:addr_reassoc` groups the first instruction of the next basic block into the previous block (`k <= hi` off-by-one)](addr-reassoc-block-end-off-by-one.md) (-O1, -O2, -Os)
- [`acf_look_through` folds a read of an address-taken single-def `VAR` after an aliasing store](acf-look-through-ignores-addrtaken-var.md) (-O1, -O2, -Os)
- [`redundant_loop_vreg_redefined` misses a two-hop backward edge carrying a post-compare def back to the compare](redundant-loop-vreg-redefined-misses-two-hop-backedge.md) (-O1, -O2, -Os)
- [Inline asm output to a `scalar_storage_order("big-endian")` member via `"=m"` or `asm goto` crashes with internal error](asm-output-sso-big-endian-memory-and-goto.md) (every level, inline asm)
- [`-Wlifetime` (`tcc_ir_lt_inline_result`): inlined call borrowing from 5+ parameters drops borrow tracking](lifetime-inline-borrow-over-4-params-dropped.md) (diagnostics, -O1 up)
- [`-Wlifetime` (`tcc_ir_lt_inline_result`): discarding an inlined `owned` return value is not reported](lifetime-inline-owned-discarded-not-reported.md) (diagnostics, -O2, -Os)
- [`-Wlifetime` (`lt_takes_return`): returning an inlined `takes(p)` call produces a false error](lifetime-takes-return-inlined-takes-false-error.md) (diagnostics, -O1 up)
- [`-Wlifetime` (`un_addr_insn`): `= undefined` variable read through a pointer (`int *p = &x; return *p;`) is silently accepted](lifetime-un-addr-undefined-pointer-deref-silent.md) (diagnostics, every level)
- [`-Wlifetime` (`un_agg_check`): `&s` of an `= undefined` aggregate passed to an inlined `in`/`inout` parameter is not reported](lifetime-un-agg-inlined-in-param-not-reported.md) (diagnostics, -O1 up)
- [`-Wreturn-local-addr` (`lt_return_local_check`): `return k ? NULL : &x;` is silently missed](lifetime-return-local-ternary-right-arm-silent.md) (diagnostics, every level)
- [`-Wnull-dereference` (`tcc_ir_null_deref_check`): `NULL + offset` (`p->b`, `p[1]`) silently disappears](lifetime-null-deref-folded-offset-missed-opt.md) (diagnostics, -O1 up)
- [`tu_is_static_global_candidate` accepts a `static` `__attribute__((alias))` variable, deleting stores read through its target](tu-is-static-global-candidate-accepts-alias.md) (-O1, -O2, -Os)
- [`tu_named_in_data` skips `SHF_EXECINSTR` sections, deleting stores to a static whose address is stored in `.text`](tu-named-in-data-skips-execinstr-section.md) (-O1, -O2, -Os)
- [`tcc_ir_collect_tu_static_reads_preopt` and summary Phase 1 miss pointer uses that precede `&g` assignment in instruction order](tu-static-reads-linear-order-misses-backward-use.md) (-O1, -O2, -Os)
- [`arm_extract_add_imm_base` ignores barrel shifts on `ADD`, dropping the shift on fused `LOAD_INDEXED`/`STORE_INDEXED`](arm-extract-add-imm-base-ignores-barrel-shift.md) (-O1, -O2, -Os)
- [`arm_param_never_written` ignores `op.is_lval`, allowing `shl_add_load_indexed` to move `*param` across an overwriting store](arm-param-never-written-ignores-lval.md) (-O1, -O2, -Os)
- [`attr_format_end` leaks the `$`-operand table when a `-Werror=format` error ends the compilation inside `fmt_run`](format-run-used-array-leaked-when-error-unwinds.md) (memory leak, fatal-error path)
- [`-Wformat` drops conditional format arms passed through a `format_arg` function](format-arg-conditional-arms-dropped.md) (diagnostics, every level)
- [`-Wconversion` false-warns on local initializations from comparisons, `& C`, and narrow arithmetic](wconversion-local-init-loses-narrow-and-cmp.md) (diagnostics, every level)
- [`aligned(M)` on a variable of an `aligned(N)` typedef is ignored when `M < N`](typedef-aligned-overrides-variable-aligned.md) (every level)
- [`diag_option` strips `=...` unconditionally: `#pragma GCC diagnostic warning "-Warray-bounds=0"` enables `-Warray-bounds`](pragma-diag-option-strips-equals-value.md) (diagnostics, every level)
- [`-Warray-bounds=2 -Wno-array-bounds -Wall` leaves `array_bounds_level` at 2](stale-array-bounds-level-after-wno.md) (diagnostics, every level)
- [`tcc_in_sys_header` ignores system-header macros, causing false `-Wempty-body` / `-Wunused-*` warnings](sys-header-macro-fe-unused-not-quiet.md) (diagnostics, every level)
- [`load_cse`: `STORE_INDEXED` computes kill size from base pointer btype instead of stored value btype](load-cse-store-indexed-width-from-base.md) (-O1, -O2, -Os)
- [`tcc -format`: `tcc-format off` region inflates `st->out_line` via `&st->junk`, corrupting `st->vlines` for later blocks](format-off-junk-inflates-out-line-vlines.md) (`tcc -format`)
- [`tcc -format`: wrapping after a mid-line `*/` indents the wrapped line to the wrong column](format-wrap-bcom-close-resets-col.md) (`tcc -format`)
- [`tcc -format`: wrapping inside `(` followed by a trailing comment uses `(`+1 instead of `ContinuationIndentWidth`](format-wrap-opener-with-comment-wrong-col.md) (`tcc -format`)
- [`tcc -format`: `fw_scan` counts UTF-8 codepoints while `ft_write_tok` counts bytes, mis-indenting wrapped lines after UTF-8 text](format-wrap-utf8-codepoint-vs-byte-col.md) (`tcc -format`)
- [`tir_emit_struct` drops struct `aligned(N)` and member padding on structs with bitfields](tir-emit-struct-bitfield-drops-alignment.md) (`TCC_IR_SAVE`)
- [`TCC_IR_SAVE` truncates long parameter lists in `tir_decl_str` and `tir_write_decls` into broken C syntax](tir-save-truncates-long-decl-params.md) (`TCC_IR_SAVE`)
- [`TCC_IR_SAVE` truncates struct tag names at 255 characters in `tb[256]`, colliding distinct structs](tir-save-truncates-long-struct-tag.md) (`TCC_IR_SAVE`)
- [x86_64 inline asm rejects a matching constraint in a non-first alternative (`"r,0"`)](x86-asm-multi-alt-matching-constraint-rejected.md) (x86_64 backend, every level)
- [`cast<as(T)>(fn)` on an identical function pointer type is rejected](yasc-cast-as-fnptr-same-type-rejected.md) (yasc, every level)
- [`yc_need` and `yc_int_bits` use `_BitInt` storage container width instead of `BITINT_WIDTH`](yasc-cast-bitint-uses-container-width.md) (yasc, every level)
- [`yc_need` classifies non-identical `_Complex` conversions as `YC_BITS`, making `_Complex float` to `_Complex double` impossible in yasc](yasc-cast-complex-conversion-classified-as-bits.md) (yasc, every level)
- [`yc_need` rejects all `_Float16` and `__bf16` conversions with `"no such conversion"`](yasc-cast-float16-rejected-no-such-conversion.md) (yasc, every level)
- [`cast<as(int owned(...))>(plain_int)` manufactures an owned handle without `unsafe(...)`](yasc-cast-handle-forges-owned-without-unsafe.md) (yasc, diagnostics, every level)
- [`cast<align(N)>(&packed->member)` is rejected unless `-Waddress-of-packed-member` is on](yasc-cast-packed-member-align-needs-flag.md) (yasc, every level)
- [`yasc_verify_assign` skips `_Bool` (and non-pointer) targets when storing a fresh `owned` pointer result](yasc-verify-assign-skips-owned-ptr-to-bool.md) (yasc, diagnostics, every level)
- [`yasc_cast_check_enum` truncates 64-bit `(v - lo)` to 32 bits before checking range in the bitmask path](yasc-enum-cast-check-llong-truncates-diff.md) (yasc, every level)
- [`yasc_cast_check_enum` overflows `hi - lo` in `long long`, falsely trapping valid enumerators](yasc-enum-cast-check-span-signed-overflow.md) (yasc, every level)
- [`diag_in_sys_header` ignores explicit line before system-header marker when `f->sys` is set](diag-in-sys-header-ignores-line-before-sys-marker.md) (diagnostics, -O0)
- [Leaving system-header mode via `# N "file"` (without flag `3`) stays suppressed in `tcc_sys_file`](sys-header-line-marker-leave-stays-sys.md) (diagnostics, every level)
- [`-Wl,--start-group,--end-group` with `-c -o` fails with `"cannot specify output file with -c many files"`](args-parser-group-marker-breaks-compile-only.md) (driver, every level)
- [`diag_state_at_ex` misses active `#pragma GCC diagnostic` after a `#line` directive moves `line_num` backwards](diag-state-at-misses-pragma-after-backward-line-directive.md) (diagnostics, every level)
- [`error1` calls `diag_state_at` with `line == 0` before resolving `f->line_num`: deferred bodies ignore `#pragma GCC diagnostic` for warnings without `%i:`](error1-diag-state-at-called-before-line-resolved.md) (diagnostics, -O1, -O2, -Os)
- [x86_64: `backtrace()` segfaults because `x86_64_fdes` emits duplicate `rbp`-frame FDEs for `crt1.o`/`crti.o` and `tcc_eh_frame_hdr` indexes them](x86-64-backtrace-segfaults-duplicate-crt-fde.md) (x86_64 backend, every level)
- [`tcc_load_alacarte` extracts static archive members for weak undefined (`STB_WEAK`) symbols](tcc-load-alacarte-pulls-weak-undefs.md) (linker, every level)
- [`predef_materialize` drops whitespace tokens between adjacent tokens in predefined macro bodies](predef-materialize-drops-whitespace-between-tokens.md) (preprocessor, every level)
- [`yasc_const_define_c` splits floating-point literals in `constexpr` aggregate initializers at `.` and exponent signs](yasc-const-define-c-splits-float-literal.md) (yasc, every level)
- [`TCCAbiArgDesc.alignment` is `uint8_t`, truncating `aligned(256)` argument alignment to 0](abi-arg-desc-alignment-truncates-256.md) (x86_64 backend, every level)
- [x86_64: stack argument aligned > 32 (`aligned(64)`) is only 32-byte aligned at call](x86-64-stack-arg-overalign-capped-at-32.md) (x86_64 backend, every level)

## Open reports — code-size corpus gaps (2026-12-04)

Found while recovering the bench code-size corpus (`optdiff.py`). The four type features are a USER DECISION
(2026-12-04: add them); `__bf16` needs `_Float16` first, wide `_BitInt` needs the up-to-64 one first.

- [The 32-bit type macros are `int`, but arm-none-eabi-gcc predefines them as `long int`](int32-type-macros-differ-from-gcc.md) (gcc compatibility, type identity only; found fixing the report above)
- [`_Float16` code does not link with `-mfloat-abi=hard`](half-float-hard-abi-convert-helpers.md) (link error on FPU targets; found verifying the report above)
- [`__builtin_*f16`, the imaginary `f16` suffix and `_Complex _Float16` are missing](half-float-builtins-complex.md) (rejects valid C23; found verifying the report above)

## Open reports — fresh-clone `make test` (2026-12-03)

- [asm symbol names cannot contain `$` (`.global $g` is rejected, gas accepts it)](asm-symbol-name-dollar-rejected.md) (inline asm)
- [A nested function defined after a plain block-scope prototype with `deprecated` is not deprecated](nested-definition-after-plain-block-prototype-loses-deprecated.md) (front end)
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

- [unary-plus-complex-keeps-lvalue](unary-plus-complex-keeps-lvalue.md) — `+z = w` and `&(+z)` compile for a `_Complex` `z`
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
