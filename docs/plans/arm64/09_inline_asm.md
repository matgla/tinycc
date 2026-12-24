# 9. A64 inline assembler

[Plan index](README.md)

## Goal

GNU-syntax A64 in `asm()` statements and `.S` files: what glibc and SDK
headers, the torture suite, `lib/` and our own code need, then the rest of the
base ISA by table.  Upstream's `arm64-asm.c` is a 94-line stub: this is new
work, written the way `x86_64-asm.c` and `arm-thumb-asm.c` were.

## Design

- **Parser**: mnemonics with `.cond` suffixes, `w`/`x`/`s`/`d`/`q`/`v.4s`
  registers, `#imm`, shifted/extended register operands (`x1, lsl #3`,
  `w2, sxtw`), memory forms `[x, #imm]`, `[x, #imm]!`, `[x], #imm`,
  `[x, x, lsl #3]`, labels, `:lo12:sym` / `:got:sym` / `:got_lo12:sym`
  modifiers, `=imm` not supported (no literal pools; gas would accept it).
- **Encoder**: shared with step 3's `arm64-gen.c` encoders (one table of
  instruction classes, two front ends), so the asm and codegen paths cannot
  disagree.
- **Operand side** (as `arm-thumb-asm.c` for the IR): constraint solver
  honouring reserved registers and never handing out x16/x17/x18/x29/sp;
  inputs loaded as a parallel move, outputs stored through the backend's
  operand helpers; clobbers (`"x0"`, `"v8"`, `"memory"`, `"cc"`) honoured.
- **Constraints**: `r`, `w` (FP/SIMD register), `x` (v0-v15), `m`, `Q`
  (memory with base register only), `I` (add imm12), `J` (negated),
  `K`/`L` (32/64-bit logical immediate), `M`/`N` (mov immediates), `Z`
  (zero -> `xzr`/`wzr`), `0`-`9` matching, `+`/`=`/`&` modifiers.
- **Operand modifiers**: `%w0`, `%x0`, `%s0`, `%d0`, `%q0`, `%b0`, `%h0`,
  `%a0` (address), `%c0` (bare constant).
- **Directives**: the generic ones (`.text`, `.section`, `.globl`, `.p2align`,
  `.word`, `.quad`, `.type`, `.size`) exist; add `.inst`, `.arch`,
  `.arch_extension` (accepted, recorded), `.cfi_*` as on x86_64.

## Instruction coverage, in order

1. What the headers and torture suite use: `nop`, `yield`, `wfe`, `sev`,
   `dmb`/`dsb`/`isb` with options, `mrs`/`msr` of `tpidr_el0`, `cntvct_el0`,
   `cntfrq_el0`, `fpcr`, `fpsr`, `ldxr`/`stxr`/`ldaxr`/`stlxr`, LSE atomics,
   `brk`, `svc`.
2. Integer base: all of step 3's set (ALU, loads/stores, branches, `csel`
   family, bit-field ops, `adr`/`adrp`).
3. FP scalar: `fadd`.. `fcvt*`, `fmov`, `fcmp`, `fcsel`, `fmadd` family.
4. NEON: what step 8's helpers need (`ld1`/`st1`, `add`/`mul`/`cmeq`/
   `cmgt`/`bsl`/`addv`/`uaddlv`/`cnt`/`umaxv`/`uminv`/`sxtl`/`xtn`/`ext`/
   `dup`/`ins`/`umov`), then by table.
5. Crypto/CRC extensions only if a test or library asks (`crc32*`, `aes*`,
   `sha*`).

## TODO

- [ ] Encoder table shared with `arm64-gen.c` (refactor step 3's encoders
      into `arm64-enc.c`).
- [ ] Parser + `.S` assembly of `lib/` files (first user: `__clear_cache`,
      atomics).
- [ ] Operand side: constraints, modifiers, clobbers, matching operands.
- [ ] Coverage group 1; the x86_64 exclusions with asm get A64 twins
      (`#ifdef __aarch64__` next to the x86 and ARM asm, as x86_64 did).
- [ ] Groups 2-4.
- [ ] Encoding test: every instruction the assembler knows, assembled by us
      and by `llvm-mc`/gas (recorded words), compared.
- [ ] `tests/ir_tests` asm tests for aarch64 out of the exclusions.

## Done when

No aarch64 exclusion is there for inline asm; `lib/` builds its `.S` files
with `aarch64-tcc`; the encoding test covers every mnemonic.
