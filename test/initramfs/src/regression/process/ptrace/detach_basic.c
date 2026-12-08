// SPDX-License-Identifier: MPL-2.0

#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../common/test.h"
#include "../../common/yama_ptrace_scope.h"

/*
 * Regression tests for PTRACE_DETACH.
 *
 * The point that is easy to get wrong: detaching must (1) remove the tracee
 * from the tracer's tracee map, (2) discard or replace the signal recorded by
 * the ptrace-stop, and (3) wake the tracee up.  A child stuck in the ptrace
 * stop forever, or a child that is stopped again by a re-delivered SIGSTOP,
 * both look like a "successful" detach to a naive waitpid() check, so the
 * tests below observe the child through a pipe instead.
 */

/* Reads one byte from a non-blocking pipe, polling for at most `timeout_ms`. */
static int read_byte_timeout(int fd, int timeout_ms)
{
	char c = 0;

	for (int waited = 0; waited < timeout_ms; waited++) {
		ssize_t nread = read(fd, &c, 1);
		if (nread == 1) {
			// The TEST_*() macros require errno == 0, but the polling
			// above leaves EAGAIN behind on an empty pipe.
			errno = 0;
			return (unsigned char)c;
		}
		if (nread < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
			return -1;
		usleep(1000);
	}

	errno = ETIMEDOUT;
	return -1;
}

static int usr1_pipe_wr = -1;

/* Waits for a child to exit, polling for at most `timeout_ms`. */
static pid_t wait_exit_timeout(pid_t pid, int *status, int timeout_ms)
{
	for (int waited = 0; waited < timeout_ms; waited++) {
		pid_t ret = waitpid(pid, status, WNOHANG);
		if (ret != 0)
			return ret;
		usleep(1000);
	}

	return 0;
}

static void on_sigusr1(int sig)
{
	char c = 'z';
	ssize_t nwrite;

	(void)sig;
	nwrite = write(usr1_pipe_wr, &c, 1);
	(void)nwrite;
}

FN_TEST(detach_basic)
{
	SKIP_TEST_IF(read_yama_scope() == YAMA_SCOPE_NO_ATTACH);

	// A broken detach leaves the child stuck, so a write to a dead child
	// must fail with EPIPE instead of killing the test program.
	signal(SIGPIPE, SIG_IGN);

	int status = 0;

	/*
	 * Case 1: DETACH without a signal.
	 *
	 * The child blocks in read(), so "the child runs again" is only true if
	 * it can consume the byte written after the detach and answer it.
	 */
	{
		int to_child[2], from_child[2];
		TEST_SUCC(pipe(to_child));
		TEST_SUCC(pipe(from_child));

		pid_t pid = TEST_SUCC(fork());
		if (pid == 0) {
			close(to_child[1]);
			close(from_child[0]);
			for (;;) {
				char c;
				ssize_t nread = read(to_child[0], &c, 1);
				// A ptrace-stop can interrupt the read; just retry.
				if (nread < 0 && errno == EINTR)
					continue;
				if (nread != 1)
					_exit(1);
				if (c == 'x') {
					ssize_t nwrite = write(from_child[1], "y", 1);
					(void)nwrite;
					_exit(0);
				}
			}
		}

		close(to_child[0]);
		close(from_child[1]);
		TEST_SUCC(fcntl(from_child[0], F_SETFL, O_NONBLOCK));

		// Let the child block in read() so that the attach targets a
		// running thread, like `attach_basic`.
		sleep(1);
		TEST_SUCC(ptrace(PTRACE_ATTACH, pid, 0, 0));
		TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSTOPPED(status) &&
							   WSTOPSIG(status) == SIGSTOP);

		TEST_SUCC(ptrace(PTRACE_DETACH, pid, 0, 0));

		// The relation is gone, so the tracee map no longer has `pid`.
		struct user_regs_struct regs;
		TEST_ERRNO(ptrace(PTRACE_GETREGS, pid, 0, &regs), ESRCH);

		// Prove that the tracee actually resumed: it must read the byte and
		// write the answer back.
		TEST_SUCC(write(to_child[1], "x", 1));
		TEST_RES(read_byte_timeout(from_child[0], 5000), _ret == 'y');

		pid_t waited = wait_exit_timeout(pid, &status, 5000);
		TEST_RES(waited, waited == pid && WIFEXITED(status) &&
					 WEXITSTATUS(status) == 0);
		if (waited != pid) {
			// The child is stuck in the ptrace-stop: detach is broken.
			TEST_SUCC(kill(pid, SIGKILL));
		}

		close(to_child[1]);
		close(from_child[0]);
	}

	/*
	 * Case 2: DETACH must leave the signal that caused the ptrace-stop
	 * behind.  Otherwise the tracee is stopped by SIGSTOP again and the
	 * tracer is never notified about it.
	 */
	{
		int sig_pipe[2];
		TEST_SUCC(pipe(sig_pipe));

		pid_t pid = TEST_SUCC(fork());
		if (pid == 0) {
			close(sig_pipe[0]);
			usr1_pipe_wr = sig_pipe[1];
			signal(SIGUSR1, on_sigusr1);
			for (;;) {
				pause();
			}
		}

		close(sig_pipe[1]);
		TEST_SUCC(fcntl(sig_pipe[0], F_SETFL, O_NONBLOCK));

		sleep(1);
		TEST_SUCC(ptrace(PTRACE_ATTACH, pid, 0, 0));
		TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSTOPPED(status) &&
							   WSTOPSIG(status) == SIGSTOP);

		// DETACH with a signal: SIGUSR1 must be delivered, and the SIGSTOP
		// that caused the stop must not be re-delivered.
		TEST_SUCC(ptrace(PTRACE_DETACH, pid, 0, (void *)(uintptr_t)SIGUSR1));
		TEST_RES(read_byte_timeout(sig_pipe[0], 5000), _ret == 'z');

		// If SIGSTOP had been re-delivered, the child would be stopped now.
		sleep(1);
		TEST_RES(waitpid(pid, &status, WNOHANG), _ret == 0);

		TEST_SUCC(kill(pid, SIGKILL));
		TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSIGNALED(status) &&
							   WTERMSIG(status) == SIGKILL);

		close(sig_pipe[0]);
	}

	/*
	 * Case 3: DETACH is only legal in a ptrace-stop.
	 *
	 * PTRACE_CONT synchronously clears the stop state, so this does not
	 * depend on the scheduling of the tracee.
	 */
	{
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

		TEST_SUCC(ptrace(PTRACE_CONT, pid, 0, 0));
		TEST_ERRNO(ptrace(PTRACE_DETACH, pid, 0, 0), ESRCH);

		TEST_SUCC(kill(pid, SIGKILL));
		TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSIGNALED(status) &&
							   WTERMSIG(status) == SIGKILL);
	}

	/* Case 4: detaching twice reports ESRCH the second time. */
	{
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

		TEST_SUCC(ptrace(PTRACE_DETACH, pid, 0, 0));
		TEST_ERRNO(ptrace(PTRACE_DETACH, pid, 0, 0), ESRCH);

		TEST_SUCC(kill(pid, SIGKILL));
		TEST_RES(waitpid(pid, &status, 0), _ret == pid && WIFSIGNALED(status) &&
							   WTERMSIG(status) == SIGKILL);
	}
}
END_TEST()
