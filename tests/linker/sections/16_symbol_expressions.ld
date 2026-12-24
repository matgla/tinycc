/* The shapes yasos.zig's kernel scripts use for `end`, and their neighbours. */
MEMORY
{
  flash(rx) : ORIGIN = 0x10000000, LENGTH = 1024K
  ram(rw)   : ORIGIN = 0x20000000, LENGTH = 64K
}

ENTRY(_start)

reserve = 0x40;

SECTIONS
{
  .text : { *(.text*) *(.rodata*) } > flash
  after_text = .;
  .data : { __data_start__ = .; *(.data*) } > ram AT> flash
  .bss (NOLOAD) : { __bss_start__ = .; *(.bss*) *(COMMON) __bss_end__ = .; } > ram
  after_bss = .;
  PROVIDE(provided_after_bss = .);
  forward = heap_stop;
  .heap (NOLOAD) :
  {
    . = ALIGN(8);
    __end__ = .;
    end = __end__;
    PROVIDE(provided = end);
    __heap_start__ = .;
    . = . + 0x100;
    heap_dot_size = . - __heap_start__;
    heap_stop = .;
    aligned_dot = ALIGN(8);
  } > ram
  heap_size = heap_stop - __heap_start__;
  end_aligned = ALIGN(__end__, 0x100) + reserve;
  data_load_pad = LOADADDR(.data) + (heap_stop - __heap_start__);
  constant = reserve * 2;
}
