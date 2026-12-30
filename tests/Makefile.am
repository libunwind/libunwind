##
## tests/Makefile.am
##
## Process this file with **automake** to produce a Makefile.in
##

#
# This file is part of libunwind.
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

# Test binaries and scripts get installed here
testdir = ${pkglibexecdir}

AM_CPPFLAGS = $(UNW_DEBUG_CPPFLAGS) \
              $(UNW_REMOTE_CPPFLAGS) \
              $(UNW_TARGET_CPPFLAGS) \
              $(UNW_CET_CFLAGS) \
              -I$(top_srcdir)/include -I$(top_srcdir)/include/api \
              -I$(top_builddir)/include/api \
              -I$(top_srcdir)/include/tdep-$(arch) -I$(top_srcdir)/src
AM_CFLAGS = $(UNW_EXTRA_CFLAGS) -g -fno-optimize-sibling-calls
AM_CXXFLAGS = $(UNW_EXTRA_CFLAGS) -g -fno-optimize-sibling-calls

AM_LDFLAGS = $(LD_FLAGS_UNW_CET)

LOG_DRIVER = $(SHELL) $(UNW_TESTDRIVER)

EXTRA_DIST = check-namespace.sh.in \
             Gtest-nomalloc.c \
             meson.build \
             perf-startup \
             run-coredump-unwind \
             run-coredump-unwind-debug-frame \
             run-coredump-unwind-mdi \
             run-debuglink \
             run-ia64-test-dyn1 \
             run-ptrace-mapper \
             run-ptrace-misc \
             test-runner.in

CLEANFILES = test-runner
MAINTAINERCLEANFILES = Makefile.in

noinst_PROGRAMS_arch =
noinst_PROGRAMS_cdep =
noinst_PROGRAMS_common =
check_PROGRAMS_arch =
check_PROGRAMS_cdep =
check_PROGRAMS_common = test-proc-info test-static-link \
			test-strerror test-eh-frame-hdr-sdata8 \
			test-eh-frame-hdr-fde-count
check_SCRIPTS_arch =
check_SCRIPTS_cdep =
check_SCRIPTS_common =	check-namespace.sh

XFAIL_TESTS =

if REMOTE_ONLY

perf:

else
 LIBUNWIND_local = $(top_builddir)/src/libunwind.la
 LIBUNWIND_internal = $(top_builddir)/src/libunwind-local.la
if ARCH_IA64
 noinst_PROGRAMS_arch += ia64-test-dyn1
 check_SCRIPTS_arch +=	run-ia64-test-dyn1
 check_PROGRAMS_arch +=	Gia64-test-stack Lia64-test-stack		\
			Gia64-test-nat Lia64-test-nat			\
			Gia64-test-rbs Lia64-test-rbs			\
			Gia64-test-readonly Lia64-test-readonly		\
			ia64-test-setjmp ia64-test-sig
else #!ARCH_IA64
if ARCH_PPC64
 check_PROGRAMS_arch += ppc64-test-altivec ppc64-test-plt
else  #!ARCH_PPC64
if ARCH_X86_64
 check_PROGRAMS_arch +=	Gx64-test-dwarf-expressions Lx64-test-dwarf-expressions x64-unwind-badjmp-signal-frame \
			x64-test-rbp-fallback
endif #ARCH X86_64
endif #!ARCH_PPC64
endif #!ARCH_IA64

if ARCH_ARM
  check_PROGRAMS_arch += Garm-test-debug-frame-bt Larm-test-debug-frame-bt
endif

if ARCH_AARCH64
  check_PROGRAMS_arch += Garm64-test-sve-signal Larm64-test-sve-signal   \
                         aarch64-test-plt \
                         Laarch64-test-frame-record Gaarch64-test-frame-record \
                         Laarch64-test-frame-size Gaarch64-test-frame-size \
                         Laarch64-test-signal-frame Gaarch64-test-signal-frame \
                         aarch64-test-lr-fallback aarch64-test-vg-fallback
endif

if ARCH_MIPS
  check_PROGRAMS_arch += Lmips-test-resume Gmips-test-resume \
                         mips-test-signal-frame mips-test-mips16
endif

 check_PROGRAMS_cdep +=	Gtest-bt Ltest-bt				 \
			Gtest-init Ltest-init				 \
			Gtest-concurrent Ltest-concurrent		 \
			Gtest-sig-context Ltest-sig-context		 \
			Gtest-trace Ltest-trace				 \
			Gtest-get_proc_name \
			test-async-sig test-flush-cache test-init-remote \
			test-dwarf-leb128 \
			test-iterate-phdr-reentry			 \
			test-iterate-phdr-cache-null			 \
			test-mem test-reg-state Ltest-varargs		 \
			Ltest-nomalloc Ltest-nocalloc Lrs-race \
			Ltest-sig-first-insn test-getcontext-gp \
			Ltest-init-local-signal
 noinst_PROGRAMS_cdep += forker Gperf-simple Lperf-simple \
			Gperf-trace Lperf-trace

# x86_64 and s390x only validate memory addresses while unwinding when
# conservative checks are enabled, so the test can only pass there in that
# configuration.  Every other arch validates unconditionally.
if CONSERVATIVE_CHECKS
 check_PROGRAMS_cdep += Ltest-mem-validate Ltest-mem-validate-fd-leak
else #CONSERVATIVE_CHECKS
if !ARCH_X86_64
if !ARCH_S390X
 check_PROGRAMS_cdep += Ltest-mem-validate Ltest-mem-validate-fd-leak
endif
endif
endif

# Tests that exercise unw_resume, which is only unsupported on some targets
if ENABLE_UNW_RESUME_TESTS
check_PROGRAMS_cdep += Gtest-exc Ltest-exc \
                       Gtest-resume-sig Ltest-resume-sig \
                       Gtest-resume-sig-rt Ltest-resume-sig-rt
endif

if BUILD_PTRACE
 check_SCRIPTS_cdep += run-ptrace-mapper run-ptrace-misc
 check_PROGRAMS_cdep += test-ptrace
 noinst_PROGRAMS_cdep += mapper ptrace-tracee test-ptrace-misc
endif

if BUILD_SETJMP
 check_PROGRAMS_cdep += test-setjmp
endif

if USE_DWARF
 check_PROGRAMS_cdep += test-dwarf-encoded-pointer
endif

if USE_ELF32
 check_PROGRAMS_cdep += test-elf32-gnu-hash test-elf32-find-section
 check_PROGRAMS_cdep += test-elf32-dynamic-symtab
endif

if USE_ELF64
 check_PROGRAMS_cdep += test-elf64-gnu-hash test-elf64-find-section
 check_PROGRAMS_cdep += test-elf64-dynamic-symtab
endif

# run-debuglink needs objcopy and strip to build a separate debug file; it
# skips itself if they are not available.
check_SCRIPTS_cdep += run-debuglink
noinst_PROGRAMS_cdep += test-debuglink

# Doesn't need SUPPORT_CXX_EXCEPTIONS (libunwind's own _Unwind_* API): this
# just throws/catches via the toolchain's libgcc and checks that libunwind's
# DWARF unwinder can walk the frames.
check_PROGRAMS_cdep += Ltest-cxx-exceptions

if ARCH_IA64
 check_PROGRAMS_cdep += Gtest-dyn1 Ltest-dyn1
endif

if OS_LINUX
if BUILD_COREDUMP
 check_SCRIPTS_cdep += run-coredump-unwind
 noinst_PROGRAMS_cdep += crasher test-coredump-unwind

if HAVE_LZMA
 check_SCRIPTS_cdep += run-coredump-unwind-mdi
endif # HAVE_LZMA
if CONFIG_DEBUG_FRAME
if ARCH_X86_64
 check_SCRIPTS_cdep += run-coredump-unwind-debug-frame
 noinst_PROGRAMS_cdep += crasher-debug-frame
endif # ARCH_X86_64
endif # CONFIG_DEBUG_FRAME
endif # BUILD_COREDUMP
endif # OS_LINUX

perf: perf-startup Gperf-simple Lperf-simple Lperf-trace
	@echo "########## Basic performance of generic libunwind:"
	@./Gperf-simple
	@echo "########## Basic performance of local-only libunwind:"
	@./Lperf-simple
	@echo "########## Performance of fast unwind:"
	@./Lperf-trace
	@echo "########## Startup overhead:"
	@$(srcdir)/perf-startup @arch@

endif

check_PROGRAMS = $(check_PROGRAMS_common) $(check_PROGRAMS_cdep) \
		 $(check_PROGRAMS_arch)
check_SCRIPTS =	$(check_SCRIPTS_common) $(check_SCRIPTS_cdep) \
		$(check_SCRIPTS_arch)

TESTS = $(check_PROGRAMS)
# check-namespace.sh reads the built libraries with nm instead of running
# them, so it is as useful in a cross build as in a native one.
TESTS += $(check_SCRIPTS_common)
if RUN_HOST_BINARIES
 TESTS += $(check_SCRIPTS_cdep) $(check_SCRIPTS_arch)
else
# The remaining test scripts run the test programs directly, so they are of
# no use when those programs cannot be run here.  The coredump tests are the
# exception: they invoke QEMU themselves.
if BUILD_COREDUMP
if OS_LINUX
 TESTS += run-coredump-unwind
if HAVE_LZMA
  TESTS += run-coredump-unwind-mdi
endif
endif
endif
endif

# Use if arch defines but does not support PTRACE_SINGLESTEP
# ptrace request used in the tests.
XFAIL_TESTS_PTRACE_SINGLESTEP = run-ptrace-mapper run-ptrace-misc

if ARCH_MIPS
XFAIL_TESTS += $(XFAIL_TESTS_PTRACE_SINGLESTEP)
endif

if ARCH_OR1K
XFAIL_TESTS += $(XFAIL_TESTS_PTRACE_SINGLESTEP)
endif

if ARCH_RISCV
XFAIL_TESTS += $(XFAIL_TESTS_PTRACE_SINGLESTEP)
endif

if ARCH_ARM
# ARM Linux kernel >=2.6.39 removed PTRACE_SINGLESTEP emulation
XFAIL_TESTS += $(XFAIL_TESTS_PTRACE_SINGLESTEP)
endif

if ARCH_LOONGARCH64
XFAIL_TESTS += $(XFAIL_TESTS_PTRACE_SINGLESTEP)
endif

if ARCH_SPARC64
XFAIL_TESTS += $(XFAIL_TESTS_PTRACE_SINGLESTEP)
endif

noinst_PROGRAMS = $(noinst_PROGRAMS_common) $(noinst_PROGRAMS_cdep) \
	$(noinst_PROGRAMS_arch)
noinst_HEADERS = ident.h unw_test.h

do_test_subst = sed -e 's,[@]TESTS[@],$(TESTS),g' \
                    -e 's,[@]XFAIL_TESTS[@],$(XFAIL_TESTS),g' \
                    -e 's,[@]LIBDIR[@],$(libdir),g' \
                    -e 's,[@]ARCH[@],$(arch),g'
test-runner: test-runner.in Makefile
	$(AM_V_GEN)$(do_test_subst) <$(srcdir)/test-runner.in >$@
	@chmod +x test-runner

# Make the test binaries installable
test_PROGRAMS = ${check_PROGRAMS} ${noinst_PROGRAMS}
test_SCRIPTS  = ${check_SCRIPTS} test-runner

Lia64_test_readonly_SOURCES = Lia64-test-readonly.c ia64-test-readonly-asm.S
Gia64_test_readonly_SOURCES = Gia64-test-readonly.c ia64-test-readonly-asm.S
Lia64_test_stack_SOURCES = Lia64-test-stack.c ia64-test-stack-asm.S \
				ia64-test-stack.h
Gia64_test_stack_SOURCES = Gia64-test-stack.c ia64-test-stack-asm.S \
				ia64-test-stack.h
Lia64_test_rbs_SOURCES = Lia64-test-rbs.c ia64-test-rbs-asm.S ia64-test-rbs.h
Gia64_test_rbs_SOURCES = Gia64-test-rbs.c ia64-test-rbs-asm.S ia64-test-rbs.h
Lia64_test_nat_SOURCES = Lia64-test-nat.c ia64-test-nat-asm.S
Gia64_test_nat_SOURCES = Gia64-test-nat.c ia64-test-nat-asm.S
ia64_test_dyn1_SOURCES = ia64-test-dyn1.c ia64-dyn-asm.S flush-cache.S \
				flush-cache.h
ppc64_test_altivec_SOURCES = ppc64-test-altivec.c  ppc64-test-altivec-utils.c
ppc64_test_altivec_CFLAGS = $(AM_CFLAGS) -maltivec
ppc64_test_plt_SOURCES = ppc64-test-plt.c


Gx64_test_dwarf_expressions_SOURCES =  Gx64-test-dwarf-expressions.c \
  x64-test-dwarf-expressions.S
Lx64_test_dwarf_expressions_SOURCES =  Lx64-test-dwarf-expressions.c \
  x64-test-dwarf-expressions.S
Gx64_test_dwarf_expressions_CFLAGS = $(UNW_CET_CFLAGS)
Lx64_test_dwarf_expressions_CFLAGS = $(UNW_CET_CFLAGS)
x64_test_rbp_fallback_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
x64_test_rbp_fallback_SOURCES = x64-test-rbp-fallback.c \
                                x64-test-rbp-fallback-asm.S

Garm_test_debug_frame_bt_SOURCES = Garm-test-debug-frame-bt.c ident.c
Larm_test_debug_frame_bt_SOURCES = Larm-test-debug-frame-bt.c ident.c

Garm64_test_sve_signal_SOURCES = Garm64-test-sve-signal.c
Larm64_test_sve_signal_SOURCES = Larm64-test-sve-signal.c
aarch64_test_plt_SOURCES = aarch64-test-plt.c
Laarch64_test_frame_record_SOURCES = aarch64-test-frame-record.c
Gaarch64_test_frame_record_SOURCES = aarch64-test-frame-record.c
Laarch64_test_frame_size_SOURCES = aarch64-test-frame-size.c
Gaarch64_test_frame_size_SOURCES = aarch64-test-frame-size.c
Laarch64_test_signal_frame_SOURCES = aarch64-test-signal-frame.c
Gaarch64_test_signal_frame_SOURCES = aarch64-test-signal-frame.c
aarch64_test_lr_fallback_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
aarch64_test_lr_fallback_SOURCES = aarch64-test-lr-fallback.c \
                                   aarch64-test-lr-fallback-asm.S
aarch64_test_vg_fallback_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
aarch64_test_vg_fallback_SOURCES = aarch64-test-vg-fallback.c

Lmips_test_resume_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
Lmips_test_resume_SOURCES = mips-test-resume.c
Gmips_test_resume_SOURCES = mips-test-resume.c
mips_test_signal_frame_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
mips_test_signal_frame_SOURCES = mips-test-signal-frame.c
mips_test_mips16_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
mips_test_mips16_SOURCES = mips-test-mips16.c mips-test-mips16-asm.S

if COMPILER_SUPPORTS_MARCH_ARMV8_A_SVE
 Garm64_test_sve_signal_CFLAGS = $(AM_CFLAGS) -fno-inline -march=armv8-a+sve $(UNW_EXTRA_SVE_FLAGS)
 Larm64_test_sve_signal_CFLAGS = $(AM_CFLAGS) -fno-inline -march=armv8-a+sve $(UNW_EXTRA_SVE_FLAGS)
endif
# https://github.com/libunwind/libunwind/issues/512
# XFAIL_TESTS += Garm64-test-sve-signal Larm64-test-sve-signal

Gtest_init_SOURCES = Gtest-init.cxx
Ltest_init_SOURCES = Ltest-init.cxx
Ltest_cxx_exceptions_SOURCES = Ltest-cxx-exceptions.cxx

Ltest_init_local_signal_SOURCES = Ltest-init-local-signal.c Ltest-init-local-signal-lib.c

x64_unwind_badjmp_signal_frame_SOURCES = x64-unwind-badjmp-signal-frame.c
Gtest_dyn1_SOURCES = Gtest-dyn1.c flush-cache.S flush-cache.h
Ltest_dyn1_SOURCES = Ltest-dyn1.c flush-cache.S flush-cache.h
test_static_link_SOURCES = test-static-link-loc.c test-static-link-gen.c
test_static_link_LDFLAGS = -static
forker_LDFLAGS = -static
Gtest_bt_SOURCES = Gtest-bt.c ident.c
Ltest_bt_SOURCES = Ltest-bt.c ident.c
test_ptrace_misc_SOURCES = test-ptrace-misc.c ident.c
Ltest_nomalloc_SOURCES = Ltest-nomalloc.c
Ltest_nocalloc_SOURCES = Ltest-nocalloc.c
Gtest_trace_SOURCES = Gtest-trace.c ident.c
Ltest_trace_SOURCES = Ltest-trace.c ident.c
Ltest_mem_validate_SOURCES = Ltest-mem-validate.c
Gtest_get_proc_name_SOURCES = Gtest-get_proc_name.c
test_elf32_gnu_hash_SOURCES = test-elf32-gnu-hash.c
test_elf64_gnu_hash_SOURCES = test-elf64-gnu-hash.c
test_elf32_find_section_SOURCES = test-elf32-find-section.c
test_elf64_find_section_SOURCES = test-elf64-find-section.c
test_elf32_dynamic_symtab_SOURCES = test-elf32-dynamic-symtab.c
test_elf64_dynamic_symtab_SOURCES = test-elf64-dynamic-symtab.c
test_debuglink_SOURCES = test-debuglink.c

LIBUNWIND = $(top_builddir)/src/libunwind-$(arch).la
LIBUNWIND_arch = $(top_builddir)/src/libunwind-arch-$(arch).la
LIBUNWIND_ptrace = $(top_builddir)/src/libunwind-ptrace.la
LIBUNWIND_coredump = $(top_builddir)/src/libunwind-coredump.la

if USE_ELF32
LIBUNWIND_ELF = $(top_builddir)/src/libunwind-elf32.la
endif
if USE_ELF64
LIBUNWIND_ELF = $(top_builddir)/src/libunwind-elf64.la
endif
if USE_ELFXX
LIBUNWIND_ELF = $(top_builddir)/src/libunwind-elfxx.la
endif

LIBUNWIND_setjmp = $(top_builddir)/src/libunwind-setjmp.la	\
		   $(LIBUNWIND_ELF) $(LIBUNWIND)

test_async_sig_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)
test_flush_cache_LDADD = $(LIBUNWIND_local)
test_debuglink_LDADD = $(LIBUNWIND_local)
test_iterate_phdr_reentry_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)
test_iterate_phdr_cache_null_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)
test_init_remote_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
test_mem_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
test_reg_state_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
test_ptrace_LDADD = $(LIBUNWIND_ptrace) $(LIBUNWIND)
test_proc_info_LDADD = $(LIBUNWIND)
test_static_link_LDADD = $(LIBUNWIND)
test_strerror_LDADD = $(LIBUNWIND)
test_eh_frame_hdr_sdata8_SOURCES = test-eh-frame-hdr-sdata8.c
test_eh_frame_hdr_sdata8_LDADD =
test_eh_frame_hdr_fde_count_SOURCES = test-eh-frame-hdr-fde-count.c
test_eh_frame_hdr_fde_count_LDADD =
Lrs_race_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)
Ltest_varargs_LDADD = $(LIBUNWIND_local)
Ltest_sig_first_insn_LDADD = $(LIBUNWIND_local)
Ltest_sig_first_insn_CFLAGS = $(AM_CFLAGS) -fasynchronous-unwind-tables
test_getcontext_gp_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
test_getcontext_gp_LDFLAGS = $(AM_LDFLAGS) -Wl,-z,lazy
Ltest_init_local_signal_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)

Gtest_bt_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_concurrent_LDADD = $(LIBUNWIND) $(LIBUNWIND_local) $(PTHREADS_LIB)
x64_unwind_badjmp_signal_frame_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
x64_test_rbp_fallback_LDADD = $(LIBUNWIND_local)
Gtest_dyn1_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_exc_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_get_proc_name_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
test_dwarf_leb128_LDADD = $(LIBUNWIND_local)
test_elf32_gnu_hash_LDADD = $(LIBUNWIND_internal)
test_elf64_gnu_hash_LDADD = $(LIBUNWIND_internal)
test_elf32_find_section_LDADD = $(LIBUNWIND_internal)
test_elf64_find_section_LDADD = $(LIBUNWIND_internal)
test_elf32_dynamic_symtab_LDADD = $(LIBUNWIND_internal)
test_elf64_dynamic_symtab_LDADD = $(LIBUNWIND_internal)
test_dwarf_encoded_pointer_LDADD = $(LIBUNWIND_internal)
Gtest_init_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_resume_sig_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_resume_sig_rt_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_sig_context_LDADD = $(LIBUNWIND) 
Gperf_simple_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gtest_trace_LDADD=$(LIBUNWIND) $(LIBUNWIND_local)
Gperf_trace_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)

Ltest_bt_LDADD = $(LIBUNWIND_local)
Ltest_concurrent_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)
Ltest_cxx_exceptions_LDADD = $(LIBUNWIND_local)
Ltest_dyn1_LDADD = $(LIBUNWIND_local)
Ltest_exc_LDADD = $(LIBUNWIND_local)
Ltest_init_LDADD = $(LIBUNWIND_local)
Ltest_nomalloc_LDADD = $(LIBUNWIND_local) $(DLLIB)
Ltest_nocalloc_LDADD = $(LIBUNWIND_local) $(DLLIB) $(PTHREADS_LIB)
Ltest_resume_sig_LDADD = $(LIBUNWIND_local)
Ltest_resume_sig_rt_LDADD = $(LIBUNWIND_local)
Ltest_sig_context_LDADD = $(LIBUNWIND_local)
Lperf_simple_LDADD = $(LIBUNWIND_local)
Ltest_trace_LDADD = $(LIBUNWIND_local)
Lperf_trace_LDADD = $(LIBUNWIND_local)
Ltest_mem_validate_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Ltest_mem_validate_fd_leak_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)

test_setjmp_LDADD = $(LIBUNWIND_setjmp)
ia64_test_setjmp_LDADD = $(LIBUNWIND_setjmp)

if BUILD_COREDUMP
test_coredump_unwind_LDADD = $(LIBUNWIND_coredump) $(LIBUNWIND)
# ARM defaults to -fno-asynchronous-unwind-tables, so GCC only emits .ARM.exidx
# entries for C++ exception-propagating functions; pure C functions get CANTUNWIND.
# Other platforms (x86, x86_64, aarch64, ...) default to -fasynchronous-unwind-tables
# and always emit .eh_frame for all functions.  The MDI test strips the binary,
# removing .debug_frame (non-SHF_ALLOC), leaving only .ARM.exidx for unwinding.
# -funwind-tables forces proper .ARM.exidx entries for all functions so the
# stripped binary can be unwound.
crasher_CFLAGS = $(AM_CFLAGS) -funwind-tables
# CFI only in .debug_frame, and a realigned frame with DWARF expressions.
crasher_debug_frame_SOURCES = crasher.c
crasher_debug_frame_CFLAGS = $(AM_CFLAGS) -fno-exceptions -fno-asynchronous-unwind-tables \
			     -fno-unwind-tables -DCRASHER_REALIGN
endif

Gia64_test_nat_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gia64_test_stack_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gia64_test_rbs_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Gia64_test_readonly_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Lia64_test_nat_LDADD = $(LIBUNWIND_local)
Lia64_test_stack_LDADD = $(LIBUNWIND_local)
Lia64_test_rbs_LDADD = $(LIBUNWIND_local)
Lia64_test_readonly_LDADD = $(LIBUNWIND_local)
ia64_test_dyn1_LDADD = $(LIBUNWIND)
ia64_test_sig_LDADD = $(LIBUNWIND)
ppc64_test_altivec_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
ppc64_test_plt_LDADD = $(LIBUNWIND)

Gx64_test_dwarf_expressions_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Lx64_test_dwarf_expressions_LDADD = $(LIBUNWIND_local)

Garm_test_debug_frame_bt_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Larm_test_debug_frame_bt_LDADD = $(LIBUNWIND_local)

Garm64_test_sve_signal_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
Larm64_test_sve_signal_LDADD = $(LIBUNWIND_local)
aarch64_test_plt_LDADD = $(LIBUNWIND)
Laarch64_test_frame_record_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
Laarch64_test_frame_record_LDADD = $(LIBUNWIND_internal)
Gaarch64_test_frame_record_LDADD = $(LIBUNWIND_arch)
Laarch64_test_frame_size_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
Laarch64_test_frame_size_LDADD = $(LIBUNWIND_internal)
Gaarch64_test_frame_size_LDADD = $(LIBUNWIND_arch)
Laarch64_test_signal_frame_CFLAGS = $(AM_CFLAGS) -DUNW_LOCAL_ONLY
Laarch64_test_signal_frame_LDADD = $(LIBUNWIND_local)
Gaarch64_test_signal_frame_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
aarch64_test_lr_fallback_LDADD = $(LIBUNWIND_local) $(PTHREADS_LIB)
aarch64_test_vg_fallback_LDADD = $(LIBUNWIND_local)

Lmips_test_resume_LDADD = $(LIBUNWIND_local)
Gmips_test_resume_LDADD = $(LIBUNWIND) $(LIBUNWIND_local)
mips_test_signal_frame_LDADD = $(LIBUNWIND_local)
mips_test_mips16_LDADD = $(LIBUNWIND_local)

# Also copy scripts with .sh extension (for other scripts)
# Using explicit absolute path and .PHONY to avoid VPATH issues
.PHONY: %.sh

%.sh:
	cp $(abs_srcdir)/$@ $@
