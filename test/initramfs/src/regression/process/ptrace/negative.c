// SPDX-License-Identifier: MPL-2.0

#define _GNU_SOURCE

#include <errno.h>
#include <signal.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../common/test.h"
#include "../../common/yama_ptrace_scope.h"

/*
 * Negative tests for the ptrace entry checks (P1-4).
 *
 * These cases only assert that the kernel rejects an operation with the right
 * errno; the interesting property is that the rejection leaves no tracee
 * relation behind, which the follow-up DETACH / GETREGS checks verify.
 *
 * Known gaps (tracked in docs/ptrace-design.md §4.5):
 *  - "tracer is not the main thread" (EOPNOTSUPP) needs pthreads; this test
 *    directory does not link pthreads yet.
 *
 * The "attach by a non-ancestor process" case is covered by
 * `nonancestor_attach_eperm` below: both the target and the tracer drop to
 * uid/gid 1000, so the capability gate allows the access and Yama scope 1 has
 * to reject it.
 */
FN_TEST(negative)
{
	SKIP_TEST_IF(read_yama_scope() == YAMA_SCOPE_NO_ATTACH);

	int status = 0;

	// Attaching to ourselves is rejected before any tracing relation exists.
	TEST_ERRNO(ptrace(PTRACE_ATTACH, getpid(), 0, 0), EPERM);

	// A tid that does not exist is reported as ESRCH.
	TEST_ERRNO(ptrace(PTRACE_ATTACH, 1000000, 0, 0), ESRCH);

	// A second ATTACH to an already-traced thread is rejected with EPERM.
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

	TEST_ERRNO(ptrace(PTRACE_ATTACH, pid, 0, 0), EPERM);

	// Rejecting the second ATTACH must not disturb the existing relation.
	TEST_SUCC(ptrace(PTRACE_DETACH, pid, 0, 0));

	// Once detached, the tracee is no longer in the tracer's table.
	TEST_ERRNO(ptrace(PTRACE_DETACH, pid, 0, 0), ESRCH);

	struct user_regs_struct regs;
	TEST_ERRNO(ptrace(PTRACE_GETREGS, pid, 0, &regs), ESRCH);

	// Another process that is not the tracer cannot operate on the tracee,
	// even though it has the same privileges as the tracer.
	TEST_SUCC(ptrace(PTRACE_ATTACH, pid, 0, 0));
	TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSTOPPED(status) &&
						   WSTOPSIG(status) == SIGSTOP);

	pid_t other = TEST_SUCC(fork());
	if (other == 0) {
		struct user_regs_struct other_regs;

		errno = 0;
		long ret = ptrace(PTRACE_GETREGS, pid, 0, &other_regs);
		int getregs_errno = errno;

		errno = 0;
		long detach_ret = ptrace(PTRACE_DETACH, pid, 0, 0);
		int detach_errno = errno;

		_exit(ret == -1 && getregs_errno == ESRCH && detach_ret == -1 &&
			      detach_errno == ESRCH
			      ? 0
			      : 1);
	}

	TEST_RES(waitpid(other, &status, 0), _ret == other && WIFEXITED(status) &&
						   WEXITSTATUS(status) == 0);

	// Clean up the still-attached tracee.
	TEST_SUCC(ptrace(PTRACE_DETACH, pid, 0, 0));
	TEST_SUCC(kill(pid, SIGKILL));
	TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSIGNALED(status) &&
						   WTERMSIG(status) == SIGKILL);
}
END_TEST()

FN_TEST(nonancestor_attach_eperm)
{
	// This case needs Yama's Relational scope (default) and root (to switch
	// the two children to uid/gid 1000).
	SKIP_TEST_IF(read_yama_scope() != 1);
	SKIP_TEST_IF(geteuid() != 0);

	int pipefd[2];
	TEST_SUCC(pipe(pipefd));

	pid_t target = TEST_SUCC(fork());
	if (target == 0) {
		close(pipefd[0]);
		if (setresgid(1000, 1000, 1000) != 0 ||
		    setresuid(1000, 1000, 1000) != 0)
			_exit(2);
		char c = 0;
		if (write(pipefd[1], &c, 1) != 1) {
			_exit(3);
		}
		close(pipefd[1]);
		for (;;) {
			pause();
		}
	}

	close(pipefd[1]);
	char c;
	TEST_RES(read(pipefd[0], &c, 1), _ret == 1);
	close(pipefd[0]);

	// The tracer is a sibling of the target: not an ancestor, and it has the
	// same uid/gid as the target but no CAP_SYS_PTRACE.
	pid_t tracer = TEST_SUCC(fork());
	if (tracer == 0) {
		if (setresgid(1000, 1000, 1000) != 0 ||
		    setresuid(1000, 1000, 1000) != 0)
			_exit(2);

		errno = 0;
		long ret = ptrace(PTRACE_ATTACH, target, 0, 0);
		int attach_errno = errno;
		_exit(ret == -1 && attach_errno == EPERM ? 0 : 1);
	}

	int status = 0;
	TEST_RES(waitpid(tracer, &status, 0),
		 _ret == tracer && WIFEXITED(status) && WEXITSTATUS(status) == 0);

	TEST_SUCC(kill(target, SIGKILL));
	TEST_RES(waitpid(target, &status, 0), _ret == target && WIFSIGNALED(status) &&
						   WTERMSIG(status) == SIGKILL);
}
END_TEST()
