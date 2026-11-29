// SPDX-License-Identifier: MPL-2.0
//
// P1 实验：ATTACH 产生的 SIGSTOP 在 Linux 上长什么样？
// 期望（Linux 6.6）：
//   WIFSTOPPED=1 WSTOPSIG=19 (Stopped (signal))
//   si_signo=19 si_code=128 (SI_KERNEL) si_pid=0 si_uid=0
//   rip/rsp/rax 是有效值
//   最后 child killed: WIFSIGNALED=1 WTERMSIG=9
//
// 用法（在 dev 容器里）：
//   gcc -g -O0 -o /tmp/attach_siginfo attach_siginfo.c && /tmp/attach_siginfo
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void)
{
	pid_t pid = fork();
	if (pid == 0) {
		for (;;)
			pause();
	}

	sleep(1);
	if (ptrace(PTRACE_ATTACH, pid, 0, 0) == -1) {
		perror("attach");
		return 1;
	}

	int status = 0;
	if (waitpid(pid, &status, 0) == -1) {
		perror("waitpid");
		return 1;
	}
	printf("WIFSTOPPED=%d WSTOPSIG=%d (%s)\n", WIFSTOPPED(status),
	       WSTOPSIG(status), strsignal(WSTOPSIG(status)));

	siginfo_t si;
	memset(&si, 0, sizeof(si));
	if (ptrace(PTRACE_GETSIGINFO, pid, 0, &si) == 0) {
		printf("si_signo=%d si_code=%d si_pid=%d si_uid=%d\n",
		       si.si_signo, si.si_code, si.si_pid, si.si_uid);
	} else {
		perror("getsiginfo");
	}

	struct user_regs_struct regs;
	memset(&regs, 0, sizeof(regs));
	if (ptrace(PTRACE_GETREGS, pid, 0, &regs) == 0) {
		printf("rip=0x%llx rsp=0x%llx rax=0x%llx\n",
		       (unsigned long long)regs.rip,
		       (unsigned long long)regs.rsp,
		       (unsigned long long)regs.rax);
	} else {
		perror("getregs");
	}

	ptrace(PTRACE_KILL, pid, 0, 0);
	waitpid(pid, &status, 0);
	printf("child killed: WIFSIGNALED=%d WTERMSIG=%d\n",
	       WIFSIGNALED(status), WTERMSIG(status));
	return 0;
}
