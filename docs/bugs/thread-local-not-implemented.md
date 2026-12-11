# `_Thread_local` / `thread_local` is not implemented

## Repro

```c
_Thread_local int x;
```

```
armv8m-tcc -c t.c
t.c:1: error: _Thread_local is not implemented
```

The same through libc's `<threads.h>` (`thread_local`), which C11 requires a
hosted implementation with `<threads.h>` to support.

## Expected

The declaration compiles.  YasOS runs one thread per process, so static
storage would give the right behaviour on `armv8m-YasOS` today; a target with
threads needs real TLS.  Which of the two to do is undecided.

## Found

2026-12-01, auditing libc's `threads.yc` against POSIX.1-2024.  libc defines
the macro and nothing in the tree uses it.

**Fix complexity:** L (estimate by GLM-5.4 from the report and the code it names: Missing feature: _Thread_local needs a design decision (static storage vs real TLS) and then parsing, symbol attributes and backend TLS relocations across the frontend and tccelf.)
