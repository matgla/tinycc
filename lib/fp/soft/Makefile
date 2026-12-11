# Soft Floating Point Library Makefile
# Builds software implementations of ARM EABI floating point functions

include ../../../config.mak

FP_CC ?= $(CC)
FP_CFLAGS ?= $(CFLAGS)

# divc3.c: complex division (__divsc3/__divdc3), in every variant (see the file)
# fp16.c: binary16 conversions (_Float16, __fp16), the libgcc entry points
# bf16.c: bfloat16 conversions (__bf16), the libgcc entry points
SRCS = fadd.c fmul.c fdiv.c fcmp.c dadd.c dmul.c ddiv.c dconv.c dcmp.c conv.c conv64.c divc3.c fp16.c bf16.c f2d_stub.S fcmp_asm.S dcmp_asm.S
BUILD_DIR ?= build
OBJS = $(addprefix $(BUILD_DIR)/,$(SRCS:.c=.o))
OBJS := $(OBJS:.S=.o)

override FP_CFLAGS += -O2 -Wall -Wextra -I../.. -I../../../include

# Architecture flags for ARM cross-compilation.  -mfloat-abi=soft is
# load-bearing (divc3.c says why): this is the soft variant, so its C float
# arithmetic must be calls into this archive even when the compiler's default
# -mfpu is an FPU -- a cross configured for a board by build_rootfs.sh
# (-DCONFIG_TCC_DEFAULT_FPU=ARM_FPU_RP2350) put VFP/DCP code in __divsc3 /
# __divdc3 here, and a part without that unit faults on it (NOCP).
ARCH_FLAGS = -mcpu=cortex-m33 -mthumb -mfloat-abi=soft
override FP_CFLAGS += $(ARCH_FLAGS)

all: $(BUILD_DIR) $(OBJS)

$(BUILD_DIR):
	@mkdir -p $@

$(BUILD_DIR)/%.o: %.c
	$(FP_CC) $(FP_CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.S
	$(FP_CC) $(FP_CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean
