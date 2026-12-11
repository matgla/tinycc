"""The expectation filter of test_qemu.py keeps program output that happens to occur inside the build log."""
from test_qemu import _strip_compiler_output

LOG = ["/x/armv8m-tcc -ccompat -mcpu=cortex-m33 -O1 -c f.c -o f.o",
       "GC: removing unused section '.rodata..33' (36 bytes)",
       "f.c:19: warning: implicit declaration of function 'g'",
       "Build complete: /tmp/f_O1.elf"]


def test_short_number_output_is_kept():
    assert _strip_compiler_output(["6"], LOG) == ["6"]
    assert _strip_compiler_output(["33", "36 bytes"], LOG) == ["33", "36 bytes"]


def test_diagnostics_are_removed():
    assert _strip_compiler_output(["f.c:19: warning: implicit declaration of function 'g'", "6"], LOG) == ["6"]


def test_whole_log_line_is_removed():
    assert _strip_compiler_output(["Build complete: /tmp/f_O1.elf", "1"], LOG) == ["1"]
