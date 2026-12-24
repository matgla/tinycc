# Queue: IR check reports on gcc.dg, not all looked at

`scripts/ir_check.py -O 2 -n 40 <gcc testsuite>/gcc.dg`, 2026-12-02. 7573 files, compiled with -ccompat. For each `open` line:
[../ir_checks.md](../ir_checks.md), "Reading a report". The result is a report in `docs/bugs/`, a fix of the tool, or a line in
`tests/formal/ir_check_known.txt`. "known" was assigned by pass and shape, not run for every line; confirm it after the fix.

| file | function | pass | tool | message | state |
|---|---|---|---|---|---|
| 20020607-1.c | num_equality_op | param_home_fwd | irexec | input 0: memory differs at event 0, return  (at 22) | known: param-home-fwd-ignores-derived-pointer-store |
| darwin-sections.c | foo | global_init | irexec | input 0: returns 0x10a, was 0x109 (at 50) | open |
| guality/nrv-1.c | f | sret_nrvo | irexec | input 0: memory differs at event 0, call abort (at 6) | tool: the check's model of the sret buffer was wrong; no report any more |
| memset-1.c | memset | tail_recursion | irexec | input 0: still running after 2025 steps; the program takes 6 (at 12) | tool: the function calls itself through `__builtin_memset`; the interpreter runs the C library's instead |
| nrv1.c | f | sret_nrvo | irexec | input 0: memory differs at event 0, call abort (at 5) | tool: the check's model of the sret buffer was wrong; no report any more |
| pr100292.c | foo | const_var_prop | irexec | input 0: writes address 0x7f, which the program never does (at 8) | open |
| pr102478.c | foo | ssa:fold | irverify | V3 at 8: phi T4 reads T5 from block 1, which nothing defines by then | open |
| pr107986-1.c | foo | ssa:iv_strength_reduction | irexec | input 0: memory differs at event 0, return  (at 24) | open |
| pr109071.c | sparx5_set | sl_forward | irexec | input 0: memory differs at event 2, return  (at 23) | open |
| pr109071_12.c | sparx5_set | sl_forward | irexec | input 0: memory differs at event 2, return  (at 23) | open |
| pr125579.c | c | ssa:fold | irverify | V3 at 5: phi T2 reads T5 from block 1, which nothing defines by then | open |
| pr49069.c | foo | ssa:fold | irverify | V3 at 12: phi T6 reads T7 from block 4, which nothing defines by then | open |
| pr56494.c | foo | ssa:fold | irverify | V3 at 13: phi T11 reads T12 from block 1, which nothing defines by then | open |
| pr61060.c | memset | tail_recursion | irexec | input 0: still running after 2021 steps; the program takes 5 (at 3) | tool: the function calls itself through `__builtin_memset`; the interpreter runs the C library's instead |
| pr68513.c | fn14 | ssa:fold | irverify | V3 at 17: phi T7 reads T11 from block 5, which nothing defines by then | open |
| torture/pr103181.c | foo | ssa:fold | irverify | V3 at 80: phi T72 reads T75 from block 1, which nothing defines by then | open |
| torture/pr103458.c | foo | ssa:fold | irverify | V3 at 19: phi T5 reads T9 from block 11, which nothing defines by then | open |
| torture/pr124742-1.c | memset | tail_recursion | irexec | input 0: still running after 2021 steps; the program takes 5 (at 3) | tool: the function calls itself (`memset`); the interpreter runs the C library's instead |
| Winfinite-recursion-3.c | memcmp | tail_recursion | irexec | input 0: still running after 2021 steps; the program takes 5 (at 3) | tool: the function calls itself through `__builtin_memcmp`; the interpreter runs the C library's instead |
| Winfinite-recursion-5.c | memcmp | tail_recursion | irexec | input 0: still running after 2021 steps; the program takes 5 (at 3) | tool: the function calls itself through `__builtin_memcmp`; the interpreter runs the C library's instead |
| compat/vector-1_y.c | test_v1di | regalloc | irexec | input 0: event 0 is call pass_v1di, was call abort (at 47) | not a bug: `mode(V1DI)` is not supported (warning) and stays `int`; the program then reads the half of a union nothing wrote |
| compat/vector-1a_y.c | test_v1di | regalloc | irexec | input 0: event 0 is call pass_v1di, was call abort (at 47) | not a bug: `mode(V1DI)` is not supported (warning) and stays `int`; the program then reads the half of a union nothing wrote |
| compat/vector-1b_y.c | test_v1di | regalloc | irexec | input 0: event 0 is call pass_v1di, was call abort (at 47) | not a bug: `mode(V1DI)` is not supported (warning) and stays `int`; the program then reads the half of a union nothing wrote |
| torture/pr55964.c | f | ssa:licm | irverify | V3 at 26: LOAD reads T7, which nothing before it defines | open |
| torture/pr77479.c | vr | ssa:licm | irverify | V3 at 12: CMP reads T1, which nothing before it defines | open |
| torture/pr77479.c | vr | ssa:licm | irexec | input 1: still running after 2213 steps; the program takes 53 (at 12) | open |
| torture/pr92328.c | ja | ssa:fold | irverify | V3 at 23: phi T9 reads T16 from block 4, which nothing defines by then | open |
| torture/vec-cvt-1.c | us2f | compact_nops_pre_slfwd | irexec | input 0: memory differs at event 0, return  (at 2) | open |
| torture/vec-cvt-1.c | us2d | compact_nops_pre_slfwd | irexec | input 0: memory differs at event 0, return  (at 2) | open |
| tree-ssa/pr107273-2.c | main | ssa:fold | irverify | V3 at 22: phi T19 reads T27 from block 4, which nothing defines by then | open |
| vect/vect-intfloat-conversion-4b.c | main1 | compact_nops_pre_slfwd | irexec | input 0: memory differs at event 0, return  (at 32) | open |
| vect/vect-simd-clone-pr123794.c | foo | compact_nops_pre_slfwd | irexec | input 0: memory differs at event 1, return  (at 2) | open |
| analyzer/data-model-1.c | test_35 | ssa:branch | irexec | input 0: event 1, call __analyzer_eval: argument 0 is 0x0, was 0x1 (at 11) | known: branch-folds-address-of-two-params-equal |
| fold-addr-1.c | bar | ssa:branch | irexec | input 0: returns 0x1, was 0x0 (at 4) | known: branch-folds-address-of-two-params-equal |
| tree-ssa/ssa-ccp-3.c | test6 | ssa:branch | irexec | input 0: event 0 is call link_error, was return  (at 13) | known: branch-folds-address-of-two-params-equal |
| tree-ssa/ssa-pre-18.c | bar | ssa_rename | irexec | input 2: returns 0x94507022, was 0x37 (at 8) | known: cfg-entry-loop-header-misses-phi |
| pr30172-1.c | test4 | sl_forward | irexec | input 8: memory differs at event 0, return  (at 39) | known: complex-mul-result-overwrites-operand (the frontend's IR is wrong first) |
| analyzer/ice-pr113496.c | util_format_colormask_descutil_format_colormask | dead_pre_inf | irexec | input 0: still running after 2029 steps; the program takes 7 (at 7) | known: dead-pre-inf-ignores-fall-off-return |
| pr105458.c | yj | dead_pre_inf | irexec | input 0: still running after 2397 steps; the program takes 99 (at 16) | known: dead-pre-inf-ignores-fall-off-return |
| pr80788.c | foo | dead_pre_inf | irexec | input 0: still running after 2057 steps; the program takes 14 (at 14) | known: dead-pre-inf-ignores-fall-off-return |
| pr82597.c | ch | dead_pre_inf | irexec | input 3: still running after 2053 steps; the program takes 13 (at 51) | known: dead-pre-inf-ignores-fall-off-return |
| pr97567.c | k | dead_pre_inf | irexec | input 21: still running after 2181 steps; the program takes 45 (at 42) | known: dead-pre-inf-ignores-fall-off-return |
| torture/pr57147-3.c | GC_find_limit | dead_pre_inf | irexec | input 0: still running after 2029 steps; the program takes 7 (at 7) | known: dead-pre-inf-ignores-fall-off-return |
| torture/pr83418.c | yj | dead_pre_inf | irexec | input 0: still running after 2397 steps; the program takes 99 (at 16) | known: dead-pre-inf-ignores-fall-off-return |
| vect/pr60382.c | foo | dead_pre_inf | irexec | input 13: still running after 2133 steps; the program takes 33 (at 34) | known: dead-pre-inf-ignores-fall-off-return |
| tree-ssa/phiprop-3.c | foo | ssa:licm_field_ptr | irexec | input 3: returns 0xfe, was 0x0 (at 18) | known: licm-field-ptr-hoists-over-pointer-change |
| tree-ssa/phiprop-4.c | foo | ssa:licm_field_ptr | irexec | input 3: returns 0xfe, was 0x0 (at 18) | known: licm-field-ptr-hoists-over-pointer-change |
| tree-ssa/phiprop-5.c | foo | ssa:licm_field_ptr | irexec | input 0: returns 0xe, was 0xd6 (at 17) | known: licm-field-ptr-hoists-over-pointer-change |
| tree-ssa/phiprop-7.c | bar | ssa:licm_field_ptr | irexec | input 0: still running after 2537 steps; the program takes 134 (at 3) | known: licm-field-ptr-hoists-over-pointer-change |
| 20020517-1.c | foo | ssa:load_cse | irexec | input 0: event 0 is call abort, was return  (at 8) | known: load-cse-narrow-constant-ignores-load-sign |
| 20020517-1.c | main | ssa:load_cse | irexec | input 0: event 0 is call abort, was call exit (at 8) | known: load-cse-narrow-constant-ignores-load-sign |
| pr48335-2.c | f2 | ssa:guard_collapse | irexec | input 1: event 0, call bar: argument 0 is 0x0, was 0x643000 (at 17) | known: load-cse-partial-store-keeps-slot-value |
| pr48335-2.c | f3 | ssa:guard_collapse | irexec | input 1: event 0, call bar: argument 0 is 0x0, was 0x51600000 (at 17) | known: load-cse-partial-store-keeps-slot-value |
| torture/pr79536.c | fn1 | ssa:load_cse | irexec | input 1: returns 0x1, was 0x0 (at 30) | known: load-cse-slot-write-keeps-indexed-loads |
| graphite/isl-ast-gen-if-2.c | foo | ssa:loop_const_sim | irexec | input 0: returns 0x0, was 0x39d (at 13) | known: loop-const-sim-rotated-conditional-sum |
| pr54669.c | foo | ssa:loop_unroll | irexec | input 0: still running after 2109 steps; the program takes 27 (at 17) | known: loop-unroll-drops-final-counter-value |
| torture/pr100934.c | main | ssa:loop_unroll | irexec | input 6: memory differs at event 0, return  (at 45) | known: loop-unroll-drops-final-counter-value |
| pr105533.c | foo | ssa:vrp | irexec | input 4: returns 0x0, was 0x80000000 (at 14) | fixed: vrp-mul-in-64bit-expansion-becomes-zero |
| pr90838.c | ctz4 | ssa:vrp | irexec | input 0: returns 0x22, was 0x1f (at 19) | fixed: vrp-mul-in-64bit-expansion-becomes-zero |
| ipa/ipa-sra-30.c | kill | ssa_rename | irexec | input 0: returns 0xad417ee7, was 0x5ea6764b (at 11) | known: cfg-entry-loop-header-misses-phi |
| ipa/ipa-sra-31.c | kill | ssa_rename | irexec | input 0: returns 0xad417ee7, was 0x5ea6764b (at 11) | known: cfg-entry-loop-header-misses-phi |
| loop-3.c | modlookup | ssa:phi_simplify | irverify | V3 at 4: CMP reads T21, which nothing before it defines | open |
| pr106844.c | fde_merge_i2 | ssa:phi_simplify | irverify | V3 at 0: TEST_ZERO reads T4, which nothing before it defines | open |
| torture/pr106182.c | test | ssa:phi_simplify | irverify | V3 at 0: ASSIGN reads T20, which nothing before it defines | open |
| 20040916-1.c | bar | ssa:phi_simplify | irverify | V3 at 10: OR reads T11, which nothing before it defines | same family as cfg-entry-loop-header? |
| tree-ssa/split-path-4.c | powi_cost | ssa:phi_simplify | irverify | V3 at 0: CMP reads T6, which nothing before it defines | same family as cfg-entry-loop-header? |
| tree-ssa/split-path-4.c | powi_cost | ssa:phi_simplify | irverify | V3 at 9: ADD reads T5, which nothing before it defines | same family as cfg-entry-loop-header? |
| vect/bb-slp-63.c | h | ssa:phi_simplify | irverify | V3 at 10: OR reads T7, which nothing before it defines | same family as cfg-entry-loop-header? |
| vect/bb-slp-63.c | h | ssa:phi_simplify | irverify | V3 at 14: ASSIGN reads T6, which nothing before it defines | same family as cfg-entry-loop-header? |
| pr104389.c | foo | value_tracking | irexec | input 0: returns 0xfff80000, was 0x7ff80000 (at 4) | sign of a NaN: allowed, not a bug |
| pr104389.c | bar | value_tracking | irexec | input 0: returns 0xfff80000, was 0x7ff80000 (at 3) | sign of a NaN: allowed, not a bug |
| pr95115.c | x | value_tracking | irexec | input 0: returns 0xfff80000, was 0x7ff80000 (at 4) | sign of a NaN: allowed, not a bug |

## Crashes and timeouts of the compiler

Re-run 2026-12-24 at 586333f6bf: the six crashes and both timeouts are gone (pr59992.c takes 5.7 s at -O2). The table above was
not re-run; many of its `known` rows name reports that are closed since.

- atomic-invalid-2.c -O2: signal/rc -11
- cleanup-1.c -O2: signal/rc -11
- cpp/_Pragma6.c -O2: signal/rc -11
- cpp/paste13.c -O2: timeout
- dfp/pragma-float-const-decimal64-3.c -O2: signal/rc -11
- pr14649-1.c -O2: signal/rc -11
- pr59992.c -O2: timeout
- tree-ssa/ssa-copyprop-2.c -O2: signal/rc -11
