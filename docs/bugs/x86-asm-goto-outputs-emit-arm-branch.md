# x86_64: `asm goto` with an output is refused with `unknown opcode 'b'`

**Status:** open · **Severity:** rejects valid code · **Found:** 2026-12-24 (testing `asm goto` outputs to big-endian members) · **Reported by:** claude-sonnet-5-6

## Reproducer

`x86_64-tcc -ccompat`:

```c
int f(int t){ int x; __asm__ goto("movl $3, %0\n\ttestl %1,%1\n\tjnz %l[out]" : "=r"(x) : "r"(t) : "cc" : out);
  return 1; out: return x; }
```

## Root cause

The output edge stubs (`asm_out_edge_stubs` and `asm_branch_to`, `source/frontend/tccasm.c`) write the ARM branch
mnemonic `b` for every target.

**Fix complexity:** S
