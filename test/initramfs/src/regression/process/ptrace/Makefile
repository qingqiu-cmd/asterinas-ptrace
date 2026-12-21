# SPDX-License-Identifier: MPL-2.0

# `debuggee` needs a fixed address layout so `debugger.c` can parse
# its ELF by `st_value`.
# TODO: Support per-target flags and remove this directory-wide hack.
EXTRA_C_FLAGS := -no-pie -lpthread

ifneq ($(HOST_PLATFORM), x86_64-linux)
C_OBJS_FILTER += \
	attach_basic \
	diff_matrix \
    perf_bench \
	ptrace_tracer \
	tracee_openat \
	detach_basic \
	getregset_basic \
	getregset_fpu \
	negative \
	debuggee \
	debugger \
	read_write_regs
endif

include ../../common/Makefile
