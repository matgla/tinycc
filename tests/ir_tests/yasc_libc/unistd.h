/* libs/libc's unistd/io.yc contracts, for the -Wlifetime tests (see stdlib.h) */
#pragma once
#pragma yasc
int close(int drop ?owned(close) fd);
