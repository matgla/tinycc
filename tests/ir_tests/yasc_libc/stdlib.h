/* The libc contracts the -Wlifetime tests compile against (-isystem this
 * directory): libs/libc's (stdlib/malloc.yc, stdlib/rand.yc), written out.
 * `#include <stdlib.h>` would otherwise read whatever libc the compiler's
 * system path holds -- YasOS's yasc modules for a cross built by
 * build_rootfs.sh, the host's glibc for one configured on its own, where free
 * is plain C and every test of what it releases fails.  A system header's
 * prototype also keeps what the checker knows of the program's globals. */
#pragma once
#pragma yasc
void free(drop void *?owned ptr);
void *?owned(free) malloc(__SIZE_TYPE__ size);
void *?owned(free) calloc(__SIZE_TYPE__ n, __SIZE_TYPE__ sz);
void *?@(owned(free), takes(ptr)) realloc(void *?owned ptr, __SIZE_TYPE__ size);
void *?@(owned(free), takes(p)) reallocarray(void *?owned p, __SIZE_TYPE__ n, __SIZE_TYPE__ m);
int rand(void);
