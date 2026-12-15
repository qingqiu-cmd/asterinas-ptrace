// SPDX-License-Identifier: MPL-2.0

#define _GNU_SOURCE

#include <elf.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../common/test.h"
#include "../../common/yama_ptrace_scope.h"

#ifndef NT_FPREGSET
#define NT_FPREGSET 2
#endif
#ifndef NT_X86_XSTATE
#define NT_X86_XSTATE 0x202
#endif

/*
 * Regression tests for the FPU regsets (NT_FPREGSET / NT_X86_XSTATE).
 *
 * Linux 6.6 behaviour (WSL2):
 *  - NT_FPREGSET is capped at 512 bytes;
 *  - NT_X86_XSTATE size is CPU-dependent and reported back via iov_len;
 *  - both require an iov_len that is a multiple of 8;
 *  - iov_len == 0 succeeds; larger lengths are truncated.
 */
FN_TEST(getregset_fpu)
{
	SKIP_TEST_IF(read_yama_scope() == YAMA_SCOPE_NO_ATTACH);

	int status = 0;
	pid_t pid = TEST_SUCC(fork());
	if (pid == 0) {
		for (;;) {
			pause();
		}
	}

	sleep(1);
	TEST_SUCC(ptrace(PTRACE_ATTACH, pid, 0, 0));
	TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSTOPPED(status) &&
						   WSTOPSIG(status) == SIGSTOP);

	// NT_FPREGSET is capped at 512 bytes.
	unsigned char fp[512];
	memset(fp, 0, sizeof(fp));
	struct iovec fp_iov = { .iov_base = fp, .iov_len = sizeof(fp) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_FPREGSET,
			 &fp_iov));
	TEST_RES(fp_iov.iov_len, fp_iov.iov_len == 512);

	// A larger buffer is truncated to 512 and reports 512.
	unsigned char fp_big[4096];
	struct iovec fp_big_iov = { .iov_base = fp_big, .iov_len = sizeof(fp_big) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_FPREGSET,
			 &fp_big_iov));
	TEST_RES(fp_big_iov.iov_len, fp_big_iov.iov_len == 512);
	TEST_RES(memcmp(fp_big, fp, 512), _ret == 0);

	// The XSTATE size is CPU-dependent; ask generously first.
	unsigned char xs[8192];
	struct iovec xs_iov = { .iov_base = xs, .iov_len = sizeof(xs) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			 &xs_iov));
	size_t xsize = xs_iov.iov_len;
	TEST_RES(xsize, xsize >= 512 && xsize <= sizeof(xs));

	// A short, aligned read returns only that prefix.
	unsigned char xs_short[512];
	struct iovec xs_short_iov = { .iov_base = xs_short, .iov_len = sizeof(xs_short) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			 &xs_short_iov));
	TEST_RES(memcmp(xs_short, xs, sizeof(xs_short)), _ret == 0);

	// A length that is not a multiple of 8 is rejected.
	unsigned char bad[100];
	struct iovec bad_iov = { .iov_base = bad, .iov_len = sizeof(bad) };
	TEST_ERRNO(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			  &bad_iov),
		   EINVAL);

	// Zero length succeeds.
	struct iovec zero_iov = { .iov_base = xs, .iov_len = 0 };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			 &zero_iov));
	TEST_RES(zero_iov.iov_len, zero_iov.iov_len == 0);

	// SETREGSET round-trips the snapshot.
	struct iovec set_xs = { .iov_base = xs, .iov_len = xsize };
	TEST_SUCC(ptrace(PTRACE_SETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			 &set_xs));
	TEST_RES(set_xs.iov_len, set_xs.iov_len == xsize);

	unsigned char xs_again[8192];
	struct iovec again_iov = { .iov_base = xs_again, .iov_len = sizeof(xs_again) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			 &again_iov));
	TEST_RES(memcmp(xs_again, xs, xsize), _ret == 0);

	// SETREGSET with a larger iov_len only consumes xsize bytes.
	struct iovec set_big = { .iov_base = xs, .iov_len = sizeof(xs) };
	TEST_SUCC(ptrace(PTRACE_SETREGSET, pid, (void *)(uintptr_t)NT_X86_XSTATE,
			 &set_big));
	TEST_RES(set_big.iov_len, set_big.iov_len == xsize);

	// FPU regset on a process that is not traced by us fails with ESRCH.
	pid_t other = TEST_SUCC(fork());
	if (other == 0) {
		for (;;) {
			pause();
		}
	}
	struct iovec other_iov = { .iov_base = fp, .iov_len = sizeof(fp) };
	TEST_ERRNO(ptrace(PTRACE_GETREGSET, other, (void *)(uintptr_t)NT_FPREGSET,
			  &other_iov),
		   ESRCH);
	TEST_SUCC(kill(other, SIGKILL));
	TEST_RES(waitpid(other, &status, 0), _ret == other && WIFSIGNALED(status) &&
						   WTERMSIG(status) == SIGKILL);

	TEST_SUCC(kill(pid, SIGKILL));
	TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSIGNALED(status) &&
						   WTERMSIG(status) == SIGKILL);
}
END_TEST()
