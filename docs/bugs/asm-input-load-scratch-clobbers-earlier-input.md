# Inline-asm `"r"` input materialization (`MACH_OP_SYMBOL`, `MACH_OP_CHAIN_REL`, large stack offset) clobbers another asm input register

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tcc_gen_mach_load_to_reg`) · **Reported by:** Antigravity, 2026-12-16

## Summary
The doc comment on `tcc_gen_mach_load_to_reg` (`source/backend/arch/arm/thumb/arm-thumb-gen.c:874-876`) states that it loads directly into `dest_reg` without clobbering other live registers when `asm_gen_code` loads multiple operands sequentially. However, three explicit paths in `tcc_gen_mach_load_to_reg` allocate an unsaved scratch register with only `(1u << dest_reg)` excluded:
1. `MACH_OP_SYMBOL` with `needs_deref` (line 931: `get_scratch_reg_for_sym_addr(sym, 0, excl)`),
2. `MACH_OP_CHAIN_REL` with `chain_depth > 1` (line 956: `resolve_chain_base(..., excl, ...)`), and
3. `MACH_OP_PARAM_STACK` / `MACH_OP_SPILL` / `MACH_OP_SYMBOL` / `MACH_OP_CHAIN_REL` whose offset exceeds `imm12` (> 4095), causing `load_from_base` (`arm-thumb-emit.c:2645`) to call `th_offset_to_reg_ex(..., (1u << r) | (1u << base))`.

Because IR liveness does not track registers already loaded or still awaited by `asm_gen_code`'s `loads[]` loop, the scratch allocator returns an un-saved GPR (`saved == 0`) that holds another asm input's source or already-loaded destination, silently overwriting it with a symbol address, static-chain frame pointer, or stack offset. (Sibling of `docs/bugs/asm-vfp-input-scratch-clobbers-earlier-input.md`, which only covers `MACH_OP_VFP_REG` hitting `default:`.)

## Reproducer

1) `MACH_OP_SYMBOL` (`needs_deref`) — `out/t1_asm_sym_clobber.c` (judge verdict `o0`):
```c
#include <stdio.h>
// expect: 306 885 507

int g1 = 100, g2 = 200, g3 = 300, g4 = 400;
struct S { int pad[3]; int x; };
struct S gs = { {1, 2, 3}, 555 };

__attribute__((noinline))
int test_sym_clobber_1(int a, int b, int c)
{
    int r;
    __asm__ volatile(
        ".syntax unified\n\t"
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4\n\t"
        "adds %0, %0, %5"
        : "=&r"(r)
        : "r"(a), "r"(b), "r"(c), "r"(g1), "r"(g2)
        : "cc"
    );
    return r;
}

__attribute__((noinline))
int test_sym_clobber_2(int a, int b)
{
    int r;
    __asm__ volatile(
        ".syntax unified\n\t"
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4"
        : "=&r"(r)
        : "r"(a), "r"(b), "r"(gs.x), "r"(g3)
        : "cc"
    );
    return r;
}

__attribute__((noinline))
int test_sym_addr_and_val(int a)
{
    int *p;
    int v;
    __asm__ volatile(
        ".syntax unified\n\t"
        "mov %0, %2\n\t"
        "adds %1, %3, %4"
        : "=&r"(p), "=&r"(v)
        : "r"(&g4), "r"(a), "r"(g1)
        : "cc"
    );
    return *p + v;
}

int main(void)
{
    printf("%d %d %d\n",
           test_sym_clobber_1(1, 2, 3),
           test_sym_clobber_2(10, 20),
           test_sym_addr_and_val(7));
    return 0;
}
```

| build | output |
|---|---|
| expected | `306 885 507` |
| tcc `-O0`, `-O1`, `-O2`, `-Os` | `-2147483341 334 -2147483148` (same wrong code at all levels) |

`-O0` / `-O1` / `-O2` / `-Os` code for `test_sym_clobber_1`:
```
4: mov r3, r2          @ %3 = r3 = c
6: ldr r3, [pc, #24]   @ &g1 clobbers r3 (%3)
8: ldr r4, [r3, #0]    @ %4 = g1
a: ldr r3, [pc, #24]   @ &g2 clobbers r3 (%3) again
c: ldr r5, [r3, #0]    @ %5 = g2
```

2) `MACH_OP_CHAIN_REL` (`chain_depth > 1`) — `out/t2_asm_chain_clobber.c` (judge verdict `o0`):
```c
#include <stdio.h>
// expect: 125

__attribute__((noinline))
int outer(int x)
{
    int a = x + 10;
    __attribute__((noinline)) int mid(int y)
    {
        int b = y + 20;
        __attribute__((noinline)) int inner(int p, int q, int r)
        {
            int res;
            __asm__ volatile(
                "add %0, %1, %2\n\t"
                "add %0, %0, %3\n\t"
                "add %0, %0, %4\n\t"
                "add %0, %0, %5"
                : "=&r"(res)
                : "r"(p), "r"(q), "r"(r), "r"(a), "r"(b)
            );
            return res;
        }
        return inner(1, 2, 3);
    }
    return mid(80);
}

int main(void)
{
    printf("%d\n", outer(9));
    return 0;
}
```

| build | output |
|---|---|
| host / expected | `125` |
| tcc `-O0`, `-O1`, `-O2`, `-Os` | `-2130706340` (`resolve_chain_base` picks `r0` for `a`, overwriting `p` before `mov r1, r0`) |

3) `MACH_OP_PARAM_STACK` > 4095 via `load_from_base` -> `th_offset_to_reg_ex` — `out/t26_asm_large_frame_clobber.c` (judge verdict `o0`):
```c
#include <stdio.h>
// expect: 160

__attribute__((noinline))
int test_large_frame_4in(int p0, int p1, int p2, int p3, int p4)
{
    volatile int big[1200];
    big[0] = 10;
    big[1199] = 20;
    int s = 0;
    __asm__ volatile(
        ".syntax unified\n\t"
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4\n\t"
        "adds %0, %0, %5"
        : "=&r"(s)
        : "r"(p0), "r"(p1), "r"(p2), "r"(p3), "r"(p4)
        : "cc"
    );
    return s + big[0] + big[1199];
}

int main(void)
{
    printf("%d\n", test_large_frame_4in(10, 20, 30, 40, 30));
    return 0;
}
```

| build | output |
|---|---|
| expected | `160` |
| tcc `-O0`, `-O1`, `-O2`, `-Os` | `4982` (`movw r0, #4816` in `th_offset_to_reg_ex` clobbers `p0` in `r0` before `mov r1, r0`) |

## Root cause
Pass: none (backend, every optimization level).
- `source/backend/arch/arm/thumb/arm-thumb-asm.c:579-592` (`asm_gen_code` prolog `loads[]` loop) calls `tcc_gen_mach_load_to_reg(loads[l].dest, &mop)` sequentially for each input operand without reserving the registers of already-loaded or pending input operands in `scratch_global_exclude`.
- `source/backend/arch/arm/thumb/arm-thumb-gen.c:931` (`MACH_OP_SYMBOL` with `needs_deref`) calls `get_scratch_reg_for_sym_addr(sym, 0, excl)` with `excl = (1u << dest_reg)`.
- `source/backend/arch/arm/thumb/arm-thumb-gen.c:956` (`MACH_OP_CHAIN_REL` with `chain_depth > 1`) calls `resolve_chain_base(tcc_state->ir, op->u.chain.chain_index, excl, ...)` with `excl = (1u << dest_reg)`.
- `source/backend/arch/arm/thumb/arm-thumb-gen.c:904, 911, 934, 947, 960` call `load_from_base`, which at `source/backend/arch/arm/thumb/arm-thumb-emit.c:2645` calls `th_offset_to_reg_ex` when an offset exceeds `imm12`, again excluding only `(1u << r) | (1u << base)`.

Missing condition: `tcc_gen_mach_load_to_reg` (when invoked from `asm_gen_code` across multiple operands) must not allocate an un-saved scratch register that collides with any other input operand's source or already-loaded destination register, or must materialize addresses/chain pointers directly in `dest_reg` without taking a scratch register.

## Regression lock
None.

## Likely fix
1. In `tcc_gen_mach_load_to_reg`: for `MACH_OP_SYMBOL` (`needs_deref`), load `&sym` into `dest_reg` when `addend` fits in `load_from_base`'s `imm12` (just like `MACH_OP_IMM` and `MACH_OP_SPILL`), and for `MACH_OP_CHAIN_REL`, chase the static chain directly through `dest_reg` instead of calling `resolve_chain_base` with a separate scratch.
2. In `asm_gen_code` (`arm-thumb-asm.c:543-620`), add all already-loaded `loads[m].dest` (`loads[m].dest_hi`) and pending `loads[m].src` registers to `scratch_global_exclude` around each `tcc_gen_mach_load_to_reg` call so any fallback scratch (such as `th_offset_to_reg_ex` for offsets > 4095) cannot clobber another asm input.

**Fix complexity:** S
