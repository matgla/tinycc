/* slot_const_store_fold: the byte fields of a zero-filled local fold into its
 * word store even when a parameter is read in between and the local's address
 * is taken: `T <-- P1 [LOAD]` reads the parameter's value, not memory a
 * pointer could name.  Only a load through a pointer ends the tracked words
 * (bug_slot_const_fold_load_through_ptr). */
typedef struct { unsigned clk, cmd, d0; } Pins;
typedef struct { unsigned speed, timeout; Pins pins; unsigned char width, dma, mode; } Cfg;
typedef struct { int a[4]; Cfg c; int z[2]; } Big;

Cfg pick(int k)
{
  Big x;
  const Cfg *p;
  for (int i = 0; i < 4; i++) x.a[i] = k + i;
  x.c = (Cfg){ (unsigned)k * 10u, (unsigned)k * 11u, { 1, 2, (unsigned)k }, 3, 1, 5 };
  x.z[0] = x.z[1] = k;
  p = &x.c;
  if (k > 100)
    p = (const Cfg *)&x.a[1];
  Cfg out;
  __builtin_memcpy(&out, p, sizeof out);
  return out;
}
