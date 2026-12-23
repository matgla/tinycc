/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Soft-float `(float)d` turns a NaN whose payload is only in the low 29 mantissa bits into Infinity */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
__attribute__((noinline)) float cv(double d){ return (float)d; }
__attribute__((noinline)) double mk(uint32_t hi, uint32_t lo){ uint64_t u=((uint64_t)hi<<32)|lo; double d; memcpy(&d,&u,8); return d; }
int main(void){
  uint32_t his[]={0x7ff00000,0x7ff00000,0x7ff00000,0xfff00000,0x7ff80000,0x7ff00001,0x7ff00000,0x7ff1ffff};
  uint32_t los[]={1,0xffffffff,0x1fffffff,5,0,0,0x20000000,0};
  for(unsigned i=0;i<8;i++){ float f=cv(mk(his[i],los[i])); printf("%d %d\n",(int)isnan(f),(int)isinf(f)); }
  return 0;
}
