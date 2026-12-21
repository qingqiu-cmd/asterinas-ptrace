// SPDX-License-Identifier: MPL-2.0

#include <fcntl.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

int main(void)
{
	for (;;) {
		long fd = syscall(SYS_openat, AT_FDCWD, "/etc/hosts", O_RDONLY, 0);
		if (fd >= 0) {
			char buf[64];
			(void)syscall(SYS_read, fd, buf, sizeof(buf));
			(void)syscall(SYS_write, STDERR_FILENO, buf, 0);
			(void)syscall(SYS_close, fd);
		}

		struct timespec ts = { .tv_sec = 0, .tv_nsec = 200000000 };
		(void)nanosleep(&ts, NULL);
	}
}
