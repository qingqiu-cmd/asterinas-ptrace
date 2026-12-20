#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void bench_attach(int n) {
    uint64_t total_attach = 0, total_wait = 0;
    int status;

    for (int i = 0; i < n; i++) {
        int p[2];
        if (pipe(p) != 0) { perror("pipe"); exit(1); }

        pid_t pid = fork();
        if (pid == 0) {
            close(p[0]);
            char c = 'R';
            if (write(p[1], &c, 1) != 1) _exit(1);
            close(p[1]);
            for (;;) pause();
        }

        close(p[1]);
        char c;
        if (read(p[0], &c, 1) != 1) { perror("read"); exit(1); }
        close(p[0]);

        uint64_t t0 = now_ns();
        if (ptrace(PTRACE_ATTACH, pid, 0, 0) != 0) { perror("attach"); exit(1); }
        uint64_t t1 = now_ns();
        waitpid(pid, &status, 0);
        uint64_t t2 = now_ns();

        total_attach += t1 - t0;
        total_wait += t2 - t1;

        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }

    printf("PERF_ATTACH n=%d attach_syscall_avg_ns=%.1f wait_avg_ns=%.1f attach_plus_wait_avg_ns=%.1f\n",
           n, (double)total_attach / n, (double)total_wait / n,
           (double)(total_attach + total_wait) / n);
}

static void bench_roundtrip(int n) {
    int status;
    pid_t pid = fork();
    if (pid == 0) {
        ptrace(PTRACE_TRACEME, 0, 0, 0);
        raise(SIGSTOP);
        for (int i = 0; i < n; i++) raise(SIGSTOP);
        _exit(0);
    }

    waitpid(pid, &status, 0);

    uint64_t total = 0;
    for (int i = 0; i < n; i++) {
        uint64_t t0 = now_ns();
        if (ptrace(PTRACE_CONT, pid, 0, 0) != 0) { perror("cont"); exit(1); }
        waitpid(pid, &status, 0);
        uint64_t t1 = now_ns();
        total += t1 - t0;
    }

    printf("PERF_ROUNDTRIP n=%d avg_ns=%.1f\n", n, (double)total / n);

    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
}

static void bench_syscall(int n) {
    int status;

    uint64_t base_total;
    {
        int p[2];
        if (pipe(p) != 0) { perror("pipe"); exit(1); }

        pid_t pid = fork();
        if (pid == 0) {
            close(p[0]);
            char c = 'R';
            if (write(p[1], &c, 1) != 1) _exit(1);
            close(p[1]);
            for (int i = 0; i < n; i++) syscall(SYS_getpid);
            _exit(0);
        }

        close(p[1]);
        char c;
        if (read(p[0], &c, 1) != 1) { perror("read"); exit(1); }
        close(p[0]);

        uint64_t t0 = now_ns();
        waitpid(pid, &status, 0);
        uint64_t t1 = now_ns();
        base_total = t1 - t0;
    }

    uint64_t traced_total;
    long stops = 0;
    {
        pid_t pid = fork();
        if (pid == 0) {
            ptrace(PTRACE_TRACEME, 0, 0, 0);
            raise(SIGSTOP);
            for (int i = 0; i < n; i++) syscall(SYS_getpid);
            _exit(0);
        }

        waitpid(pid, &status, 0);

        uint64_t t0 = now_ns();
        if (ptrace(PTRACE_SYSCALL, pid, 0, 0) != 0) { perror("syscall cont"); exit(1); }

        for (;;) {
            if (waitpid(pid, &status, 0) < 0) break;
            if (WIFEXITED(status) || WIFSIGNALED(status)) break;
            if (WIFSTOPPED(status)) {
                stops++;
                if (ptrace(PTRACE_SYSCALL, pid, 0, 0) != 0) { perror("syscall cont"); exit(1); }
            }
        }

        uint64_t t1 = now_ns();
        traced_total = t1 - t0;
    }

    printf("PERF_SYSCALL n=%d baseline_total_ns=%llu traced_total_ns=%llu stops=%ld extra_total_ns=%lld extra_per_syscall_ns=%.1f extra_per_stop_ns=%.1f\n",
           n,
           (unsigned long long)base_total,
           (unsigned long long)traced_total,
           stops,
           (long long)traced_total - (long long)base_total,
           (double)((long long)traced_total - (long long)base_total) / n,
           stops > 0 ? (double)((long long)traced_total - (long long)base_total) / stops : 0.0);
}

int main(int argc, char **argv) {
    int n_attach = argc > 1 ? atoi(argv[1]) : 100;
    int n_round  = argc > 2 ? atoi(argv[2]) : 500;
    int n_sys    = argc > 3 ? atoi(argv[3]) : 2000;

    bench_attach(n_attach);
    bench_roundtrip(n_round);
    bench_syscall(n_sys);

    return 0;
}
