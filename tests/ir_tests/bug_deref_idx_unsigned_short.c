/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* flat deref_indexed_fusion drops `unsigned` on the scaled-index form: `gh[i]` of `unsigned short` loads with LDRSH */
#include <stdio.h>
unsigned short gh[4] = {60000, 1, 40000, 3};
int main(void){ int i; for(i=0;i<4;i++) printf("%d ", gh[i]); printf("\n"); return 0;}
