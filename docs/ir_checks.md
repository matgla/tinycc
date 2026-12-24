# IR verifier and IR interpreter

Two checks that run inside the compiler after every IR pass, switched on by environment variables. They are compiled in
with `CONFIG_debugenv` (the default) and cost nothing when off. The interpreter names the pass that broke a function; no
bisecting. They go on after register allocation.
Both are for the ARM cross (32-bit pointers); x86_64-tcc runs the verifier only.

```
TCC_IR_VERIFY=1 TCC_IR_EXEC=100 ./armv8m-tcc -ccompat -O2 -c t.c -o x.o
scripts/ir_check.py -O 1,2,s -n 30 tests/ir_tests        # a corpus, in parallel; exit code 1 on findings
```

```
irexec: t.c:f: after ssa:load_cse: input 0: returns 0x10, was 0x8 (at 9)
irverify: t.c:f: after ssa:fold: V3 at 7: CMP reads T5, which nothing before it defines
```

A corpus can hold a file on which the compiler itself takes memory without end (gcc.dg has one), so `ir_check.py` gives each
compile 768 MiB (`--mem`) and runs 8 at a time at most by default. Put a cap on the whole run too:

```
systemd-run --user --scope -q -p MemoryMax=10G -p MemorySwapMax=0 scripts/ir_check.py -O 2 -n 12 gcc.dg
```

`ir_check.py` leaves out what `tests/formal/ir_check_known.txt` explains (`--all` shows it). `--summary` counts by pass.

## The verifier (source/ir/irverify.c)

| rule | |
|---|---|
| V1 | jump and switch targets are inside the function, or one past the last instruction |
| V2 | an instruction's operands are inside the operand pool |
| V3 | a temp that is read has a definition on some path to the read |
| V4 | SSA: one definition per temp |
| V5 | SSA: a phi has one operand for each live edge into its block |
| V6 | a call has the arguments 0..n-1 it says it has |
| V7 | `TCC_IR_VERIFY=2`: a temp that is read is defined on **all** paths (noisy: partly initialised variables) |
| V8 | two instructions do not share an `orig_index`, the key of the side tables (`barrel_shifts`, `zero_half64`, `bfi_params`, ...) |
| V9 | a reader of the flags has a compare before it; a second reader stands right behind the first (the frontend's output included) |

A rule speaks only when a pass breaks it more often than the IR before it did.

## The interpreter (source/ir/irexec.c)

The reference is the frontend's IR, as it is when optimisation starts. It is run on N generated inputs and the results are
kept; after each pass that changed the function the new IR runs on the same inputs. An observable difference is reported
once per function.

**Blocks.** An object of a block is uninitialised again each time the block is entered; so is a variable, also one of an inlined
body.

**Input.** A word of memory or a parameter gets its value from a hash of the seed and the address, weighted towards small
numbers, limits, powers of two and floats. A word that is dereferenced is made a pointer to fresh memory and the run starts
again. In one input of four the pointers may be equal; such a report carries `[pointers may be equal]`.

**Observable.** Calls to unknown functions with their arguments (and the bytes visible through a pointer to the frame), the
result, traps, and at each of these points the memory others can see. An unknown call returns a hash of its arguments,
changes public memory, and writes into the frame objects it was handed. Where the types allow it, it returns in half of the
inputs a pointer to a frame object it was handed (`strchr`); the reference chooses, the later runs repeat the choice.
The callee sees and writes the whole object, also what lies before the pointer (`p[-1]`, `container_of`). At most 64 KiB of
it, and 4 KiB once the calls of one input were shown 1 MiB. Objects of that size make the interpreter slow (seconds a function).

Calls to **pure** functions are not observed, since passes merge and remove them. The result is a hash of the arguments, of
public memory and of the bytes of the frame objects that the callee could see. The reference records each call; a later
run's call has the result of the recorded one that it agrees with, and another one when there is none. `const` functions
read no memory.

**Undefined behaviour** in the reference discards the input: access outside an object, shift and division errors, a read
of a variable that was never written, results that depend on uninitialised memory or on where objects lie (four runs with
different fills, one of them with the frame and the variables moved),
`f(*p, g())` (not `f(x, g())` with a variable whose address nobody takes), the use of a returned pointer after the end of
its object's block, more than 20000 steps.

**Not covered**, counted as `unsupported`: variadic functions, asm, VLA, setjmp, complex numbers, nested functions,
aggregate loads and stores that are one instruction, calls of a function to itself, most of libc.

**Calls to functions of the same unit** are unknown calls that respect what the compiler has proven of the callee and may
use: its constant result or switch snapshot, its return range (`func_ret_zext`), the globals it may write
(`tcc_ir_call_may_write`), the bytes it writes before it reads (`fws_lookup`). A pass that starts using a new summary needs
it here too, or it is reported. `TCC_IR_EXEC_LOCAL_CALLS=0` leaves such functions out.

**After register allocation** (reports `after regalloc`, `self_store`, `region_merge`, `cross_jump`, `branch_tidy`,
`codegen`) the same inputs run on the physical operands: `machine_op_from_ir` says where each operand is, the 16 core and
32 single registers and the frame hold the values. A call destroys the caller-saved registers that the emitter does not
save around it. After every instruction the registers that `tcc_ls_find_free_scratch_reg` could hand out are destroyed:
a register that is live but not recorded shows as a wrong value. The prologue's parameter moves and the emitters' own
instruction selection are outside: `codegen` is the IR after the emitters, not the machine code.

| variable | |
|---|---|
| `TCC_IR_EXEC=N` | inputs per function |
| `TCC_IR_EXEC_SEED=N` | other inputs |
| `TCC_IR_EXEC_FUNC=name` | one function only |
| `TCC_IR_EXEC_VERBOSE=1` | why a function is unsupported, how many inputs were usable |
| `TCC_IR_EXEC_TRACE=K` | print every value of input K, in the reference and in the checked runs, and why a run stopped |
| `TCC_IR_EXEC_DUMP=1` | print the frontend's IR and the IR that failed, with registers when they are assigned |
| `TCC_IR_EXEC_REGS=0` | stop before register allocation |
| `TCC_IR_EXEC_SCRATCH=0` | do not destroy free scratch registers |
| `TCC_IR_BREAK=PASS` | sabotage after PASS, for the checks' own tests; `regalloc` puts two live values in one register |
| `TCC_IR_EXEC_STRICT=1` | a speculated load that the program never does is an error too |

## Reading a report

1. `TCC_IR_EXEC_TRACE=K` and `-dump-ir-passes=PASS` show where the two runs part.
2. Write a `main()` for that input and run it on QEMU at -O0 and at the failing level
   (`python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`). A miscompile can be hidden by a later pass: look
   at the machine code too.
3. Wrong on QEMU: `docs/bugs/`, with the function as IR (`TCC_IR_SAVE`, below) when the C is long. Right in C but the tool objects: fix the tool, or add a line with its reason to
   `ir_check_known.txt`.

Known false alarms by design: inputs in which pointers of different types are equal (C11 6.5p7), and padding bytes after a
narrow member (6.2.6.1p6).

## Adding to the interpreter

`xv_step()` executes one instruction, `xv_helper()` one library function. `xv_supported()` lists the opcodes: a new opcode
is "unsupported" until it is added there, never silently wrong. Every fix of the tool must keep
`tests/ir_tests/test_ir_checks.py` green, which checks that known miscompiles are still found.

## IR files (source/ir/tir.c)

A function can be written as IR and compiled: the body of a function marked `__attribute__((tcc_ir))` is IR, not C. The
rest of the file is C (the declarations the IR refers to, a `main()` to run it). The IR goes in where the frontend's
would: every pass, the verifier and the interpreter run on it as on any other function. A reproducer can be the IR that
breaks a pass, without a C program that happens to produce it. Like the checks, this is in `CONFIG_debugenv` builds only:
the device compiler rejects `tcc_ir`.

`TCC_IR_SAVE=DIR` writes each function the unit compiles to `DIR/<function>.c` (`TCC_IR_SAVE_FUNC=f` for one only), just
as the passes get it, and compiling that file again gives the same machine code: `scripts/tir_roundtrip.py` checks that
over a corpus (`-O 0,1,2,s --list --keep DIR`). Of tests2 at -O0..-Os, 1665 of 1776 functions are the same. The writer
says `tir: f: N things it cannot write` for inline asm, label addresses (`&&l`), nested functions and switch value
tables. What else differs is what the C unit knows that the file does not say, such as the value of a static that
nothing writes.

```
TCC_IR_SAVE=s ./armv8m-tcc -ccompat -O2 -c t.c -o t.o            # s/f.c
TCC_IR_EXEC=50 ./armv8m-tcc -ccompat -O2 -c s/f.c -o f.o          # irexec: s/f.c:f: after ssa:...
```

A hand-written body needs only instructions; the loader works out what the frontend would have said (which vregs are
float or 64-bit, which have their address taken, whether the function calls). The tests are in
`tests/ir_tests/test_tir.py`.

```c
__attribute__((tcc_ir)) int absdiff(int a, int b)
{
  0: CMP P0:i32, P1:i32;
  1: JUMPIF 4, cond(ge);
  2: SUB V0:i32, P1:i32, P0:i32;
  3: JUMP 5;
  4: SUB [target] V0:i32, P0:i32, P1:i32;
  5: RETURNVALUE [target] V0:i32;
}
```

An instruction is `N: OP [flags] dest, src1, src2;`, numbered from 0 in order, with the operands that `-dump-ir` shows for
OP. Op names are those of `-dump-ir`, except `CALLVAL`, `CALLVOID`, `PARAM`, `PARAMVOID`, `JUMP`, `JUMPIF` and `IJUMP`.
A jump's target is an instruction number, and that instruction carries `target`. Other flags are `unreachable`,
`nounroll`, `align`, `orig=N` and `line=N`.

| operand | |
|---|---|
| `T5` `V0` `P1` | temporary, variable, parameter |
| `7`, `imm(v[,vreg])`, `i64(v)`, `f32(0xbits)`, `f64(0xbits)` | constants |
| `stack(off[,vreg])` | a stack slot, `*stack(0, V1)` the variable that lives there |
| `sym(name+add[,vreg])` | a symbol's address; `*sym(g)` is `g` |
| `arg(call,idx)`, `call(id,argc)` | a call's argument, the call itself |
| `cond(eq)` | the condition of `JUMPIF`/`SETIF`: eq ne lt gt le ge ult ugt ule uge |
| `none`, `raw(9 bytes)` | no operand; an operand the writer could not spell |

A leading `*` makes the operand an lvalue, the memory at that address. A `:type` follows: `i8 u8 i16 u16 i32 u32 i64 u64
f32 f64 fn`, or `ctype(struct S)`. Flags come after the type: `!u` unsigned, `!p` parameter, `!c` complex, `!nv` no vreg,
`!a4` aligned, `!ua` unaligned, `!ap` address points to the stack, `!z(pos)` the old "no vreg" encoding, `!pin(n)`,
`!sf(n)` symbol flags, `!ld(n)`. A file the writer made starts with `.counts temps, vars, params;`, which turns the
inference off. The facts then come from directives: `.ir` (function facts), `.iv Vn` (one vreg's facts), `.pform`
(parameter homes), `.fobj`/`.fpad` (frame), `.sret`, `.swtab`/`.swhead` (switch tables), `.fpc`, `.anon` (anonymous
data), `.init NAME {bytes}` (the bytes of data the file defines) and `.written NAME` (a static the unit stores to).
`TIR_IR_FIELDS` and `TIR_IV_FIELDS` in tir.c list the keys. An error names the line of the IR file.
