#
# Tiny C Compiler Makefile for libtcc1.a
#

TOP = ..
include $(TOP)/Makefile
VPATH = $(TOPSRC)/lib $(TOPSRC)/win32/lib $(TOPSRC)/lib/fp/soft
T = $(or $(CROSS_TARGET),$(NATIVE_TARGET),unknown)
X = $(if $(CROSS_TARGET),$(CROSS_TARGET)-)
XCFG = $(or $(findstring -win,$T),-unx)
S = $(if $(findstring yes,$(SILENT)),@$(info * $@))

$(info CROSS_TARGET='$(CROSS_TARGET)')

TCC = $(TOP)/$(X)tcc$(EXESUF)
XTCC ?= $(TOP)/$(X)tcc$(EXESUF)
FP_CC := $(abspath $(TOP)/$(X)tcc$(EXESUF))
XCC = $(XTCC)
XAR = $(XTCC) -ar
# -ccompat: the runtime is regular C, not the safe-by-default dialect
XFLAGS-unx = -B$(TOPSRC) -ccompat
XFLAGS-win = -B$(TOPSRC)/win32 -I$(TOPSRC)/include -ccompat
XFLAGS = $(XFLAGS$(XCFG)) $(CROSS_FLAGS)
BFLAGS = -bt

# in order to use gcc, type: make <target>-libtcc1-usegcc=yes
arm-libtcc1-usegcc ?= no

# This makes bounds checking 40%..60% faster.
#x86_64-libtcc1-usegcc=yes
#i386-libtcc1-usegcc=yes

ifeq "$($(T)-libtcc1-usegcc)" "yes"
 XCC = $(CC)
 XAR = $(AR)
 XFLAGS = $(CFLAGS) -fPIC -fno-omit-frame-pointer -Wno-unused-function -Wno-unused-variable -mfloat-abi=hard -mfpu=fpv4-sp-d16
 BFLAGS = $(if $(CONFIG_dwarf),-gdwarf,-gstabs)
endif

I386_O = libtcc1.o alloca.o alloca-bt.o $(COMMON_O)
X86_64_O = libtcc1.o alloca.o alloca-bt.o $(COMMON_O)
ARM_O = libtcc1.o alloca.o armflush.o $(COMMON_O) $(ARM_FP_O)
ARM64_O = lib-arm64.o $(COMMON_O)
RISCV64_O = lib-arm64.o $(COMMON_O)
COMMON_O = stdatomic.o atomic.o builtin.o
WIN_O = crt1.o crt1w.o wincrt1.o wincrt1w.o dllcrt1.o dllmain.o
LIN_O = dsohandle.o
OSX_O =

# ARM Floating Point Library Objects
# Built from lib/fp/ directory for different FPU configurations
ARM_FP_O = armeabi.o armeabi_divmod.o

# backtrace/bcheck/run only for native compiler
Nat = $(if $X,no,)
Cbt = $(Nat)$(subst yes,,$(CONFIG_backtrace))
Cbc = $(Cbt)$(subst yes,,$(CONFIG_bcheck))

$(Nat)COMMON_O += runmain.o
$(Cbt)WIN_O += bt-dll.o
$(Cbc)COMMON_O += bcheck.o

# not in libtcc1.a
EXTRA_O = runmain.o bt-exe.o bt-dll.o bt-log.o bcheck.o

OBJ-i386 = $(I386_O) $(LIN_O)
# x86_64 (docs/plans/x86_64_target.md): the atomics are upstream's (lock
# cmpxchg inline asm), yasc.o is the dialect's run time (error_name)
OBJ-x86_64 = libtcc1.o builtin.o x86_64_aeabi.o x86_64_libgcc.o x86_64_vsum.o va_list.o stdatomic.o atomic.o yasc.o fp16.o bf16.o $(LIN_O)
OBJ-x86_64-osx = $(X86_64_O) va_list.o $(OSX_O)
OBJ-i386-win32 = $(I386_O) chkstk.o $(WIN_O)
OBJ-x86_64-win32 = $(X86_64_O) chkstk.o $(WIN_O)
OBJ-arm64 = $(ARM64_O) $(LIN_O)
OBJ-arm64-osx = $(ARM64_O) $(OSX_O)
OBJ-arm = $(ARM_O) $(LIN_O)
OBJ-arm-fpa = $(OBJ-arm)
OBJ-arm-fpa-ld = $(OBJ-arm)
OBJ-arm-vfp = $(OBJ-arm)
OBJ-arm-eabi = $(OBJ-arm)
OBJ-arm-eabihf = $(OBJ-arm)
OBJ-arm-wince = $(ARM_O) $(WIN_O)
OBJ-armv8m = libtcc1.o alloca.o armeabi.o armeabi_divmod.o va_list.o builtin.o arm_string.o arm_mem.o arm_copystub.o armv8m_atomic.o yasc.o fortify_printf.o ssp.o ubsan.o bitint.o
OBJ-riscv64 = $(RISCV64_O) $(LIN_O)

OBJ-extra = $(filter $(EXTRA_O),$(OBJ-$T))
OBJ-libtcc1 = $(addprefix $(X),$(filter-out $(OBJ-extra),$(OBJ-$T)))

ALL = $(addprefix $(TOP)/,$(X)libtcc1.a $(OBJ-extra))

# -fcallgraph-info: every member's .ci (frames, callees, function types,
# address-taken functions), gathered beside the archive as $(X)libtcc1.ci for
# scripts/stack_usage.py -- one `object NAME` section per member.  The
# objects are the same with and without it.
ifeq ($T,armv8m)
# The helpers (__tcc_strlen, __tcc_strncmp, ...) run in every program's inner loops.
XFLAGS += -O2
XFLAGS += -fcallgraph-info=su
ALL += $(TOP)/$(X)libtcc1.ci
endif

all: $(ALL)

$(info $(TCC))
$(TOP)/$(X)libtcc1.a : $(OBJ-libtcc1) $(TCC)
	$S$(XAR) rcs $@ $(OBJ-libtcc1)

$(TOP)/$(X)libtcc1.ci : $(TOP)/$(X)libtcc1.a
	$S(for o in $(OBJ-libtcc1:.o=.ci); do echo "object $${o%.ci}.o"; cat $$o; done) > $@

$(X)%.o : %.c $(TCC)
	$S$(XCC) -c $< -o $@ $(XFLAGS)

$(X)%.o : %.S $(TCC)
	$S$(XCC) -c $< -o $@ $(XFLAGS)

$(TOP)/%.o : %.c $(TCC)
	$S$(XCC) -c $< -o $@ $(XFLAGS)

$(TOP)/bcheck.o : XFLAGS += $(BFLAGS) -I$(TOP)
# libtcc1 is linked into modules of every GOT size and its slots come after the
# module's own, so its one global-reading member must not use the 4 KB-reach
# `ldr Rt,[r9,#imm12]` form (ctags' 13 KB GOT put chk_calls at offset 13040).
ifeq ($T,armv8m)
$(X)builtin.o : XFLAGS += -mno-sb-relative-got
# The user runtime: no exclusives, which never succeed in the RP2350's PSRAM (see
# armv8m_atomic.S).  The kernel assembles its own copy with them.
$(X)armv8m_atomic.o : XFLAGS += -DTCC_ATOMICS_PLAIN
# ssp.c reads its guard through the GOT, so it is the same case as builtin.c's
# chk_calls: a program's GOT is bigger than libtcc1's own slots and comes first.
$(X)ssp.o : XFLAGS += -mno-sb-relative-got
# ubsan.c: the static table of check kinds and the string literals, the same
$(X)ubsan.o : XFLAGS += -mno-sb-relative-got
endif
# includes tccrun.c, $(TOP) for config.h  (tccrun.c prerequisite via $(TCC))
$(TOP)/bt-exe.o : XFLAGS += -I$(TOP)

$(X)crt1w.o : crt1.c
$(X)wincrt1w.o : wincrt1.c

# Build FP libraries for ARM targets (static archives)
.PHONY: fp-libs fp-libs-shared
fp-libs:
	$(MAKE) -C fp FPU=soft TARGET=$(T) CC="$(FP_CC)" AR="$(FP_CC) -ar" CFLAGS="$(XFLAGS)"
	$(MAKE) -C fp FPU=vfpv4-sp TARGET=$(T) CC="$(FP_CC)" AR="$(FP_CC) -ar" CFLAGS="$(XFLAGS)"
	$(MAKE) -C fp FPU=vfpv5-dp TARGET=$(T) CC="$(FP_CC)" AR="$(FP_CC) -ar" CFLAGS="$(XFLAGS)"
	$(MAKE) -C fp FPU=rp2350 TARGET=$(T) CC="$(FP_CC)" AR="$(FP_CC) -ar" CFLAGS="$(XFLAGS)"

# Build shared FP libraries for dynamic linking (YasOS runtime)
fp-libs-shared:
	$(MAKE) -C fp FPU=soft TARGET=$(T) FP_CC="$(FP_CC)" FP_AR="$(FP_CC) -ar" FP_CFLAGS="$(XFLAGS)" build-shared
	$(MAKE) -C fp FPU=vfpv4-sp TARGET=$(T) FP_CC="$(FP_CC)" FP_AR="$(FP_CC) -ar" FP_CFLAGS="$(XFLAGS)" build-shared
	$(MAKE) -C fp FPU=vfpv5-dp TARGET=$(T) FP_CC="$(FP_CC)" FP_AR="$(FP_CC) -ar" FP_CFLAGS="$(XFLAGS)" build-shared
	$(MAKE) -C fp FPU=rp2350 TARGET=$(T) FP_CC="$(FP_CC)" FP_AR="$(FP_CC) -ar" FP_CFLAGS="$(XFLAGS)" build-shared

# Build armeabi.o which dispatches to correct FP library
$(X)armeabi.o : armeabi.c $(TCC)
	$S$(XCC) -c $< -o $@ $(XFLAGS)

# don't try to make it
$(TCC) : ;

clean :
	rm -f *.o *.ci $(addprefix $(TOP)/,*libtcc1.a *libtcc1.ci $(EXTRA_O))
	rm -rf build
	$(MAKE) -C fp clean

# Clean only FP libraries for a specific cross target
# Note: don't delete .checksum file here - it's needed by the parent Makefile
# after clean-fp-libs runs to save as .checksum.saved
clean-fp-libs:
	@echo "Cleaning FP libraries for $(CROSS_TARGET)..."
	@rm -f $(TOP)/lib/fp/libsoftfp.a $(TOP)/lib/fp/libvfpv4sp.a $(TOP)/lib/fp/libvfpv5dp.a $(TOP)/lib/fp/librp2350fp.a
	@rm -f $(TOP)/lib/fp/libsoftfp.so $(TOP)/lib/fp/libvfpv4sp.so $(TOP)/lib/fp/libvfpv5dp.so $(TOP)/lib/fp/librp2350fp.so
	@rm -f $(TOP)/lib/fp/libtcc1-fp-*.a
	@rm -f $(TOP)/lib/fp/build/.$(CROSS_TARGET)-fp-libs.stamp
	@rm -f $(TOP)/lib/fp/build/.$(CROSS_TARGET)-fp-libs.checksum.saved
	@rm -rf $(TOP)/lib/fp/build/soft $(TOP)/lib/fp/build/vfpv4-sp $(TOP)/lib/fp/build/vfpv5-dp $(TOP)/lib/fp/build/rp2350
	@rm -rf $(TOP)/lib/fp/build/soft-pic $(TOP)/lib/fp/build/vfpv4-sp-pic $(TOP)/lib/fp/build/vfpv5-dp-pic $(TOP)/lib/fp/build/rp2350-pic
