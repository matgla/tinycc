# A `static` local in a defer body is one object per replayed copy

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `defer_replay`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`defer` compiles its body once per exit path (`defer_replay`, which replays the captured tokens). A `static`
variable declared in the body is parsed again in each copy and so becomes a new object per exit path; the source
has one.

## Reproducer
out/s1.c (`#pragma yasc`, stated output):
```c
#pragma yasc
extern int printf(const char *, ...);
__attribute__((noinline)) int f(int a)
{
  defer { static int cnt; cnt++; printf("cnt %d\n", cnt); }
  if (a) return 1;
  return 2;
}
int main(void) { f(1); f(0); f(1); return 0; }
```

| | output |
|---|---|
| stated (one `cnt`) | `cnt 1`, `cnt 2`, `cnt 3` |
| tcc -O0, -O1, -O2, -Os | `cnt 1`, `cnt 1`, `cnt 2` |

The `return 1` copy and the `return 2` copy count apart. `arm-none-eabi-objdump -t` of s1.o (-O0) lists three
local `cnt` objects in .bss (offsets 0, 4, 8), one per compiled copy of the body.
Larger variant: out/a2.c (log 28 / 48 instead of 29 / 51; every other line agrees with a hand evaluation).

## Root cause
Pass: none (front end).
source/frontend/gen/stmt/defer.c:174-208 (`defer_replay`): each exit calls `replay_body_recovering` on the token
string, so `static int cnt;` goes through the declaration path again and allocates a new static (shown by the
symbol table above).
Missing condition: declarations with static storage duration in a defer body must be one object across copies.

## Regression lock
none

## Likely fix
Either reject `static` (and `_Thread_local`) declarations in a defer body, as `goto`, labels, `return` and `try`
are rejected ("label in a defer body", stmt/block.c:1360), or bind the first copy's Sym to the later copies.

**Fix complexity:** S (reject) / M (share)
