/* __builtin_bswap64 on a Thumb-2 core: each word reversed with REV and the
   words swapped -- no __bswapdi3 call (test_bswap64_rev_codegen.py). */
typedef unsigned long long u64;

u64 bswap64_arg(u64 x) { return __builtin_bswap64(x); }
u64 bswap64_load(const u64 *p) { return __builtin_bswap64(*p); }
u64 bswap64_add(u64 x, u64 y) { return __builtin_bswap64(x) + y; }
