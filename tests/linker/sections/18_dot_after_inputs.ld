MEMORY
{
  flash(rx) : ORIGIN = 0x10000000, LENGTH = 1024K
  ram(rw)   : ORIGIN = 0x20000000, LENGTH = 64K
}

ENTRY(_start)

pad = 0x40;

SECTIONS
{
  .text : { *(.text*) *(.rodata*) *(.got*) } > flash
  .data :
  {
    data0 = .;
    *(.data*)
    data1 = .;
    . = . + pad;
    data2 = .;
    *(.tail)
    data3 = .;
    . = ALIGN(16);
    data4 = .;
    data4_plus = . + 4;
    . = data0 + 0x100;
    data5 = .;
  } > ram AT> flash
  .bss (NOLOAD) :
  {
    bss0 = .;
    *(.bss*) *(COMMON)
    bss1 = .;
    . = . + 0x100;
    top = .;
    . = ALIGN(256);
    end_pad = .;
    *(.noinit)
    noinit_end = .;
    . = . + 5;
    bss_end = .;
  } > ram
  .heap (NOLOAD) :
  {
    . = ALIGN(8);
    heap0 = .;
    . = . + 0x80;
    heap1 = .;
  } > ram
  ASSERT(heap1 - heap0 == 0x80 && end_pad >= top, "holds")
  ASSERT(LOADADDR(.data) < 0x10100000 ? 1 : 0, "holds too")
}
