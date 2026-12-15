// SPDX-License-Identifier: MPL-2.0

#define _GNU_SOURCE

#include <elf.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../common/test.h"
#include "../../common/yama_ptrace_scope.h"

/*
 * Regression tests for PTRACE_GETREGSET / PTRACE_SETREGSET with NT_PRSTATUS.
 *
 * The length rules below were verified against Linux 6.6 (WSL2):
 *  - iov_len must be a multiple of 8; otherwise the call fails with EINVAL;
 *  - a short (but aligned) iov_len copies only that many bytes;
 *  - an iov_len larger than the regset copies the regset and reports its size;
 *  - iov_len == 0 copies nothing and succeeds.
 */
#define PRSTATUS_SIZE sizeof(struct user_regs_struct)

/* `rip` is the 17th word of `struct user_regs_struct`. */
#define RIP_OFFSET (16 * sizeof(uint64_t))

FN_TEST(getregset_basic)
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

	unsigned char full[PRSTATUS_SIZE];
	memset(full, 0, sizeof(full));
	struct iovec iov = { .iov_base = full, .iov_len = PRSTATUS_SIZE };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &iov));
	TEST_RES(iov.iov_len, iov.iov_len == PRSTATUS_SIZE);

	// Short read: a word-aligned length smaller than the regset size.
	unsigned char word[8] = { 0 };
	struct iovec short_iov = { .iov_base = word, .iov_len = sizeof(word) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS,
			 &short_iov));
	TEST_RES(short_iov.iov_len, short_iov.iov_len == sizeof(word));
	TEST_RES(memcmp(word, full, sizeof(word)), _ret == 0);

	// A length that is not word-aligned is rejected.
	unsigned char unaligned[100];
	struct iovec bad_iov = { .iov_base = unaligned, .iov_len = sizeof(unaligned) };
	TEST_ERRNO(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS,
			  &bad_iov),
		   EINVAL);

	// Larger than the regset: only PRSTATUS_SIZE bytes are copied.
	unsigned char big[4096];
	struct iovec big_iov = { .iov_base = big, .iov_len = sizeof(big) };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &big_iov));
	TEST_RES(big_iov.iov_len, big_iov.iov_len == PRSTATUS_SIZE);
	TEST_RES(memcmp(big, full, PRSTATUS_SIZE), _ret == 0);

	// Zero length is accepted and copies nothing.
	struct iovec zero_iov = { .iov_base = full, .iov_len = 0 };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS,
			 &zero_iov));
	TEST_RES(zero_iov.iov_len, zero_iov.iov_len == 0);

	// Unknown regset ids are rejected.
	struct iovec unknown_iov = { .iov_base = full, .iov_len = PRSTATUS_SIZE };
	TEST_ERRNO(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)0xdead,
			  &unknown_iov),
		   EINVAL);

	// SETREGSET writes a register and GETREGSET reads it back.
	uint64_t saved_rip;
	memcpy(&saved_rip, full + RIP_OFFSET, sizeof(saved_rip));
	uint64_t new_rip = saved_rip + 0x10;
	unsigned char modified[PRSTATUS_SIZE];
	memcpy(modified, full, sizeof(modified));
	memcpy(modified + RIP_OFFSET, &new_rip, sizeof(new_rip));
	struct iovec set_iov = { .iov_base = modified, .iov_len = PRSTATUS_SIZE };
	TEST_SUCC(ptrace(PTRACE_SETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &set_iov));

	unsigned char readback[PRSTATUS_SIZE];
	struct iovec read_iov = { .iov_base = readback, .iov_len = PRSTATUS_SIZE };
	TEST_SUCC(ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS,
			 &read_iov));
	TEST_RES(memcmp(readback + RIP_OFFSET, &new_rip, sizeof(new_rip)), _ret == 0);

	// Restore the original rip so that the tracee context stays intact.
	memcpy(modified + RIP_OFFSET, &saved_rip, sizeof(saved_rip));
	TEST_SUCC(ptrace(PTRACE_SETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &set_iov));

	// GETREGSET on a process that is not traced by us fails with ESRCH.
	pid_t other = TEST_SUCC(fork());
	if (other == 0) {
		for (;;) {
			pause();
		}
	}
	struct iovec other_iov = { .iov_base = full, .iov_len = PRSTATUS_SIZE };
	TEST_ERRNO(ptrace(PTRACE_GETREGSET, other, (void *)(uintptr_t)NT_PRSTATUS,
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
