// SPDX-License-Identifier: MPL-2.0

#define _GNU_SOURCE

#include <signal.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../common/test.h"
#include "../../common/yama_ptrace_scope.h"

/*
 * The first regression test for PTRACE_ATTACH.
 *
 * The child is kept running (pause()) instead of raising SIGSTOP itself,
 * because ATTACH must work on a thread that is already running.  The parent
 * then attaches, waits for the initial SIGSTOP stop, reads the registers to
 * prove that a ptrace-stop snapshot exists, and finally kills the child
 * because DETACH is not implemented yet.
 */
FN_TEST(attach_basic)
{
	SKIP_TEST_IF(read_yama_scope() == YAMA_SCOPE_NO_ATTACH);

	pid_t pid = TEST_SUCC(fork());
	if (pid == 0) {
		for (;;) {
			pause();
		}
	}

	// Let the child run for a while, so the attach targets a running thread.
	sleep(1);

	// ATTACH returns before the tracee necessarily stops; the stop is
	// asynchronous and is observed through waitpid() below.
	TEST_SUCC(ptrace(PTRACE_ATTACH, pid, 0, 0));

	int status = 0;
	TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSTOPPED(status) &&
						   WSTOPSIG(status) == SIGSTOP);

	// GETREGS only succeeds while the tracee is in a ptrace-stop.
	struct user_regs_struct regs = { 0 };
	TEST_SUCC(ptrace(PTRACE_GETREGS, pid, 0, &regs));
	TEST_RES(regs.rip != 0, _ret == 1);

	// There is no DETACH yet, so kill the stopped tracee to clean up.
	TEST_SUCC(kill(pid, SIGKILL));
	TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSIGNALED(status) &&
						   WTERMSIG(status) == SIGKILL);
}
END_TEST()
