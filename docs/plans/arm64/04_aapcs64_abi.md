# 4. AAPCS64 calls and varargs

[Plan index](README.md)

## Goal

The procedure call standard of Linux aarch64 exactly as gcc implements it:
argument classification, struct passing and returning, HFAs, varargs, and
the GNU extensions (nested functions, `__builtin_apply`, non-local goto).
Checked against gcc in both directions by `test_aarch64_abi.py`.  The macOS
deltas are step 10, written as switches on the same classifier.

## Rules (AAPCS64, "Procedure Call Standard for the Arm 64-bit Architecture")

Arguments are assigned left to right with NGRN (next GPR, x0-x7), NSRN (next
SIMD/FP register, v0-v7) and NSAA (next stacked argument address):

1. **HFA / HVA** (1-4 members of one FP type, `float`, `double`, `long
   double`, or one short-vector type): in NSRN.. if enough v registers remain,
   each member in its own register; else on the stack, and NSRN is set to 8 (no
   later FP argument uses registers).
2. **Composites > 16 bytes** (not HFA): copied by the caller, the copy's
   address passed as a pointer argument (**by reference**: x86_64 SysV puts
   them on the stack instead).
3. **Composites <= 16 bytes**: in 1-2 GPRs, rounded to 8; a 16-aligned one
   starts at an even NGRN; if it does not fit whole, on the stack and NGRN = 8.
4. **Scalars**: integers/pointers in a GPR (`__int128` in an even pair, step
   6), FP in a v register (`long double` as q, step 7); else on the stack.
5. **Stack**: 8-byte slots (16 for 16-aligned values), little-endian, no
   back-filling of registers.
6. **Small integer arguments**: the callee may not assume the caller extended
   them (gcc's callers do extend; ours: extend anyway, read as if not).
7. **Results**: as the first argument would be (x0/x1, v0-v3 for an HFA);
   anything else in memory at the address the caller passes in **x8**, which
   is not an argument register and is not returned.

Varargs (Linux): named arguments as above; the callee's `va_list` is

```c
typedef struct {
  void *__stack;   /* next stacked argument */
  void *__gr_top;  /* end of the GPR save area */
  void *__vr_top;  /* end of the FP save area */
  int   __gr_offs; /* negative offset from __gr_top to the next GPR arg */
  int   __vr_offs; /* negative offset from __vr_top to the next FP arg */
} va_list;         /* 32 bytes, align 8 */
```

The prologue of a variadic function stores x[NGRN]..x7 (8 bytes each) and
q[NSRN]..q7 (16 bytes each) below the frame.  `va_arg` reads from the save
area while the offset is negative, then from `__stack`.  A variadic call does
nothing special on Linux (no `%al`).

## Implementation

- The classifier: `TCCAbiArgLoc` / the call layout (`frontend/gen/builtin/call.c`,
  `ir/gen/params.c`, step 0's `TCC_ABI_*`).  `TCC_ABI_AAPCS64` beside
  `TCC_ABI_SYSV` and the AAPCS32 default.  The HFA detection exists for ARM
  hard-float (`arm_aapcs.c`): move it to shared code, extend to `long double`
  members and 4 x 16-byte vectors.
- By-reference composites: the caller copies to a frame temporary and passes
  its address -- the frontend already makes such temporaries (struct
  arguments of x86_64 larger than 16 bytes); here the address goes into the
  argument instead of the bytes.
- sret in x8: `gfunc_sret` reports "memory, pointer in x8"; the IR's hidden
  first argument becomes a hidden argument with its own register (a new
  `TCCAbiArgLoc` kind), not counted in NGRN.
- `va_start`: as x86_64's `__tcc_va_start`, expanded in the backend from
  `named_arg_reg_bytes` / `named_arg_fp_regs` / `named_arg_stack_bytes`
  (step 0 makes those non-SysV).  `va_arg` calls `__va_arg` in
  `lib/va_list.c` (a new aarch64 section: classes GPR, FP, HFA, by-reference,
  stack).
- `va_copy` is a 32-byte struct copy; `va_list` passed to glibc's
  `vprintf` must work (test).

## GNU extensions

- [ ] **Nested functions**: static chain in x18 (gcc aarch64-linux's
      register), parked by the callee's prologue in the frame at -8 as on
      x86_64; ARM's static trampolines (`ldr x18, chain_slot; b f` in .text,
      the slot in .data written by INIT_CHAIN_SLOT).
- [ ] **Non-local goto / `__label__`**: NL_SETJMP saves x19-x29, sp and the
      resume address; NL_LONGJMP reloads them.
- [ ] **`__builtin_setjmp/longjmp`**: GCC's 5-word buffer (x29, resume, sp,
      address of a save area for x19-x28, d8-d15).
- [ ] **`__builtin_apply_args` / `__builtin_apply` / `__builtin_return`**:
      block of the stack-arguments address, x0-x7, x8, q0-q7 (gcc's layout,
      checked by dumping it from gcc).

## TODO

- [ ] Shared HFA classifier (ARM output identical), aarch64 caller side for
      HFAs of float/double.
- [ ] Composites <= 16 bytes in one/two GPRs, even-register rule for
      16-aligned ones, the "does not fit -> stack, NGRN = 8" rule.
- [ ] Composites > 16 bytes by reference (caller copy + pointer).
- [ ] Results: x0/x1, v0-v3 for HFAs, x8 for memory.
- [ ] Callee side of all of the above in `ir/gen/params.c` (homes per
      register, as SysV eightbytes).
- [ ] Stack arguments: 8-byte slots, 16 for 16-aligned; aligned(32+) structs
      (pr92904's case).
- [ ] `va_list` type in `include/stdarg.h` for aarch64, `__tcc_va_start`
      expansion, `lib/va_list.c` aarch64 `__va_arg`, `va_copy`.
- [ ] `_Complex float/double` arguments and results: an HFA of 2 members.
- [ ] `test_aarch64_abi.py` green both ways at -O0..-O2 (step 2's
      generator).  Every struct size 1..40, HFAs 1..5 members, mixed, varargs
      of each class, complex.
- [ ] The four GNU extensions above, each with the torture tests that cover
      it passing.
- [ ] Torture execute -O0..-O2 with ABI tests no longer excluded.

## Done when

`test_aarch64_abi.py` passes both ways; the torture suite's ABI-dependent
execute tests are in the baseline; nested functions and the builtins pass
their torture tests.
