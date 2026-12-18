# x86_64 architecture build (docs/plans/x86_64_target.md)
#
# Called from source/backend/Makefile with ARCH=x86_64; bundles everything
# into $(BUILD_DIR)/libx86_64.a.

TOP       ?= ../../..
BUILD_DIR ?= .
CC        ?= gcc
AR        ?= ar
CFLAGS    ?=
DEFINES   ?=

SRCS = x86_64.c x86_64-gen.c x86_64-link.c x86_64-neutral.c x86_64-stubs.c x86_64-asm.c x86_64-vectorize.c x86_64-sum-idiom.c
OBJS = $(addprefix $(BUILD_DIR)/, $(SRCS:.c=.o))

CORE_HDRS = $(wildcard $(TOP)/*.h) \
	$(wildcard $(TOP)/source/include/*.h) \
	$(wildcard $(TOP)/source/ir/*.h) \
	$(wildcard $(TOP)/source/machine/*.h) \
	$(wildcard $(TOP)/source/backend/arch/x86_64/*.h)

LIB = $(BUILD_DIR)/libx86_64.a

all: $(LIB)

$(LIB): $(OBJS)
	@rm -f $@
	$(AR) rcs $@ $(OBJS)

$(BUILD_DIR)/%.o: %.c $(CORE_HDRS)
	@mkdir -p $(dir $@)
	$(CC) -o $@ -c $< $(CFLAGS) $(DEFINES) -I$(TOP) -I$(TOP)/source/ir

clean:
	rm -f $(OBJS) $(LIB)

.PHONY: all clean
