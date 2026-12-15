// SPDX-License-Identifier: MPL-2.0
//
// P2 实验：PTRACE_GETREGSET / PTRACE_SETREGSET 的 iov_len 语义。
//
// 结论（Linux 6.6.87.2, WSL2）：iov_len 必须是 8 的倍数（否则 EINVAL）；
// 短读/短写只处理给定长度；超过 regset 大小时截断到 regset 大小；
// iov_len == 0 什么都不做并成功。
//
// 用法（在 WSL 或装了 gcc 的容器里）：
//   gcc -Wall -Wextra -O0 -o /tmp/regset_iovlen regset_iovlen.c && /tmp/regset_iovlen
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

static void get_case(pid_t pid, size_t len, int null_base)
{
    unsigned char buf[8192];
    memset(buf, 0, sizeof buf);
    struct iovec iov = { .iov_base = null_base ? NULL : buf, .iov_len = len };
    errno = 0;
    long r = ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &iov);
    printf("GET  len=%-5zu base=%-4s ret=%-3ld errno=%-2d(%s) len_out=%zu\n",
           len, null_base ? "NULL" : "buf", r, errno, strerror(errno), iov.iov_len);
}

static void set_case(pid_t pid, size_t len)
{
    unsigned char buf[8192];
    memset(buf, 0, sizeof buf);
    uint64_t marker = 0x1111222233334444ULL;
    memcpy(buf, &marker, sizeof marker);
    struct iovec s = { .iov_base = buf, .iov_len = len };
    errno = 0;
    long r = ptrace(PTRACE_SETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &s);
    printf("SET  len=%-5zu ret=%-3ld errno=%-2d(%s) len_out=%zu\n",
           len, r, errno, strerror(errno), s.iov_len);
    /* restore r15 */
    unsigned char chk[216]; struct iovec g = { .iov_base = chk, .iov_len = 216 };
    ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &g);
    uint64_t old; memcpy(&old, chk, 8);
    memset(buf, 0, 216);
    memcpy(buf, &old, 8);
    struct iovec rs = { .iov_base = buf, .iov_len = 216 };
    ptrace(PTRACE_SETREGSET, pid, (void *)(uintptr_t)NT_PRSTATUS, &rs);
}

int main(void)
{
    int status;
    pid_t pid = fork();
    if (pid == 0) { for (;;) pause(); }
    sleep(1);
    if (ptrace(PTRACE_ATTACH, pid, 0, 0) != 0) { perror("attach"); return 1; }
    waitpid(pid, &status, 0);
    size_t lens[] = { 0, 8, 16, 100, 104, 200, 208, 215, 216, 217, 4096, 4200 };
    for (unsigned i = 0; i < sizeof lens / sizeof lens[0]; i++) get_case(pid, lens[i], 0);
    get_case(pid, 216, 1);
    for (unsigned i = 0; i < sizeof lens / sizeof lens[0]; i++) set_case(pid, lens[i]);
    kill(pid, SIGKILL); waitpid(pid, &status, 0);
    return 0;
}
