/* libs/libc's string/mem.yc contracts, for the -Wlifetime tests (see stdlib.h) */
#pragma once
#pragma yasc
void *borrows(s) memset(out void s[n], int v, __SIZE_TYPE__ n);
