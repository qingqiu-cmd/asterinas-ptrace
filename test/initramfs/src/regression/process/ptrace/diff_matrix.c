#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

static void dump(const char *name, long ret, int err, long wait_status, long iov_len) {
    printf("%s ret=%ld errno=%d wait_status=0x%lx WIFSTOPPED=%d WSTOPSIG=%d iov_len=%ld\n",
           name, ret, err, wait_status,
           WIFSTOPPED(wait_status) ? 1 : 0,
           WIFSTOPPED(wait_status) ? (int)WSTOPSIG(wait_status) : -1,
           iov_len);
}

int main(void) {
    long ret; int err; int status = 0; pid_t pid;

    /* A: attach self */
    errno = 0;
    ret = ptrace(PTRACE_ATTACH, getpid(), 0, 0);
    err = errno;
    dump("A_attach_self", ret, err, 0, 0);

    /* B: attach an already-traced child again */
    pid = fork();
    if (pid == 0) { pause(); _exit(0); }
    sleep(1);
    errno = 0;
    ret = ptrace(PTRACE_ATTACH, pid, 0, 0);
    err = errno;
    if (ret == 0) {
        waitpid(pid, &status, 0);
    }
    errno = 0;
    long ret2 = ptrace(PTRACE_ATTACH, pid, 0, 0);
    int err2 = errno;
    printf("B_attach_already_traced first_ret=%ld first_errno=%d second_ret=%ld second_errno=%d\n",
           ret, err, ret2, err2);
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);

    /* C: attach nonexistent tid */
    pid = fork();
    if (pid == 0) _exit(0);
    waitpid(pid, &status, 0);
    errno = 0;
    ret = ptrace(PTRACE_ATTACH, pid, 0, 0);
    err = errno;
    dump("C_attach_nonexistent", ret, err, 0, 0);

    /* D: detach untraced child */
    pid = fork();
    if (pid == 0) { pause(); _exit(0); }
    sleep(1);
    errno = 0;
    ret = ptrace(PTRACE_DETACH, pid, 0, 0);
    err = errno;
    dump("D_detach_untraced", ret, err, 0, 0);
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);

    /* E: GETREGSET with iov_len = 100, 8, 104 */
    pid = fork();
    if (pid == 0) {
        ptrace(PTRACE_TRACEME, 0, 0, 0);
        raise(SIGSTOP);
        pause();
        _exit(0);
    }
    waitpid(pid, &status, 0);
    dump("E_tracee_stopped", 0, 0, status, 0);

    unsigned char buf[4096];
    size_t lens[3] = {100, 8, 104};
    for (int i = 0; i < 3; i++) {
        memset(buf, 0, sizeof(buf));
        struct iovec iov = { .iov_base = buf, .iov_len = lens[i] };
        errno = 0;
        ret = ptrace(PTRACE_GETREGSET, pid, (void *)(uintptr_t)1 /* NT_PRSTATUS */, &iov);
        err = errno;
        char name[64];
        snprintf(name, sizeof(name), "E_getregset_len_%zu", lens[i]);
        dump(name, ret, err, 0, (long)iov.iov_len);
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);

    return 0;
}