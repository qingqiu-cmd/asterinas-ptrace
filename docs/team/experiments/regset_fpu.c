// SPDX-License-Identifier: MPL-2.0
//
// P2 实验：FPU 盒子（NT_FPREGSET / NT_X86_XSTATE）的大小与 iov_len 规则。
//
// 结论（Linux 6.6.87.2, WSL2）：两者都要求 iov_len 是 8 的倍数（否则 EINVAL）；
// NT_FPREGSET 上限 512；NT_X86_XSTATE 上限由 CPU 决定（本机 2688）；
// 超长截断，短读按长度返回，iov_len=0 成功。
//
// 用法（WSL 或带 gcc 的容器）：
//   gcc -Wall -Wextra -O0 -o /tmp/regset_fpu regset_fpu.c && /tmp/regset_fpu
//
#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

static void probe(pid_t pid, int regset, size_t len)
{
    unsigned char buf[16384]; memset(buf, 0, sizeof buf);
    struct iovec iov = { .iov_base = buf, .iov_len = len };
    errno = 0;
    long r = ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)regset, &iov);
    printf("GET regset=0x%x len=%-5zu ret=%-3ld errno=%-2d(%s) len_out=%zu\n",
           regset, len, r, errno, strerror(errno), iov.iov_len);
}

int main(void)
{
    int status;
    pid_t pid = fork();
    if (pid == 0) { for (;;) pause(); }
    sleep(1);
    if (ptrace(PTRACE_ATTACH, pid, 0, 0) != 0) { perror("attach"); return 1; }
    waitpid(pid, &status, 0);
    size_t lens[] = { 0, 8, 100, 104, 512, 832, 1024, 2688, 4096, 8192 };
    for (unsigned i = 0; i < sizeof lens/sizeof lens[0]; i++) probe(pid, NT_FPREGSET, lens[i]);
    puts("");
    for (unsigned i = 0; i < sizeof lens/sizeof lens[0]; i++) probe(pid, NT_X86_XSTATE, lens[i]);
    kill(pid, SIGKILL); waitpid(pid, &status, 0);
    return 0;
}
