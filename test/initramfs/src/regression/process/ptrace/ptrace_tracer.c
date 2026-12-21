// SPDX-License-Identifier: MPL-2.0

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

static void usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s [-a] [-c count] [-o file] <pid>\n"
		"Trace openat(2) calls in a single process.\n"
		"  -a  also trace read(2), write(2), and close(2).\n",
		prog);
}

static int read_tracee_string(pid_t pid, unsigned long addr, char *out,
			      size_t cap)
{
	size_t i = 0;

	while (i + 1 < cap) {
		long word;
		size_t j;

		errno = 0;
		word = ptrace(PTRACE_PEEKDATA, pid,
			      (void *)(uintptr_t)(addr + i), NULL);
		if (word == -1 && errno != 0)
			return -1;

		for (j = 0; j < sizeof(word) && i + 1 < cap; j++) {
			char c = ((char *)&word)[j];

			out[i++] = c;
			if (c == '\0')
				return 0;
		}
	}

	out[cap - 1] = '\0';
	return 0;
}

static void append_flag(char *buf, size_t cap, size_t *used,
			const char *name)
{
	size_t len = strlen(name);

	if (*used != 0 && *used + 1 < cap)
		buf[(*used)++] = '|';
	if (*used + len < cap) {
		memcpy(buf + *used, name, len);
		*used += len;
		buf[*used] = '\0';
	}
}

static void format_open_flags(unsigned long flags, char *buf, size_t cap)
{
	size_t used = 0;
	unsigned long known;

	switch (flags & O_ACCMODE) {
	case O_RDONLY:
		append_flag(buf, cap, &used, "O_RDONLY");
		break;
	case O_WRONLY:
		append_flag(buf, cap, &used, "O_WRONLY");
		break;
	case O_RDWR:
		append_flag(buf, cap, &used, "O_RDWR");
		break;
	default:
		append_flag(buf, cap, &used, "0");
		break;
	}

	known = O_ACCMODE | O_CREAT | O_EXCL | O_NOCTTY | O_TRUNC |
		O_APPEND | O_NONBLOCK | O_SYNC | O_CLOEXEC;
#ifdef O_DIRECTORY
	known |= O_DIRECTORY;
#endif
#ifdef O_NOFOLLOW
	known |= O_NOFOLLOW;
#endif
#ifdef O_DIRECT
	known |= O_DIRECT;
#endif

#ifdef O_CREAT
	if (flags & O_CREAT)
		append_flag(buf, cap, &used, "O_CREAT");
#endif
#ifdef O_EXCL
	if (flags & O_EXCL)
		append_flag(buf, cap, &used, "O_EXCL");
#endif
#ifdef O_NOCTTY
	if (flags & O_NOCTTY)
		append_flag(buf, cap, &used, "O_NOCTTY");
#endif
#ifdef O_TRUNC
	if (flags & O_TRUNC)
		append_flag(buf, cap, &used, "O_TRUNC");
#endif
#ifdef O_APPEND
	if (flags & O_APPEND)
		append_flag(buf, cap, &used, "O_APPEND");
#endif
#ifdef O_NONBLOCK
	if (flags & O_NONBLOCK)
		append_flag(buf, cap, &used, "O_NONBLOCK");
#endif
#ifdef O_SYNC
	if (flags & O_SYNC)
		append_flag(buf, cap, &used, "O_SYNC");
#endif
#ifdef O_CLOEXEC
	if (flags & O_CLOEXEC)
		append_flag(buf, cap, &used, "O_CLOEXEC");
#endif
#ifdef O_DIRECTORY
	if (flags & O_DIRECTORY)
		append_flag(buf, cap, &used, "O_DIRECTORY");
#endif
#ifdef O_NOFOLLOW
	if (flags & O_NOFOLLOW)
		append_flag(buf, cap, &used, "O_NOFOLLOW");
#endif
#ifdef O_DIRECT
	if (flags & O_DIRECT)
		append_flag(buf, cap, &used, "O_DIRECT");
#endif

	if ((flags & ~known) != 0) {
		char unknown[32];

		snprintf(unknown, sizeof(unknown), "0x%lx", flags & ~known);
		append_flag(buf, cap, &used, unknown);
	}
}

static int wait_stopped(pid_t pid, int *status)
{
	for (;;) {
		pid_t ret = waitpid(pid, status, 0);

		if (ret == -1 && errno == EINTR)
			continue;
		if (ret == -1)
			return -1;
		return ret == pid ? 0 : -1;
	}
}

enum tracked_syscall {
	TRACK_NONE,
	TRACK_OPENAT,
	TRACK_READ,
	TRACK_WRITE,
	TRACK_CLOSE,
};

int main(int argc, char **argv)
{
	pid_t pid = -1;
	int count = 1;
	int track_all = 0;
	const char *output = NULL;
	FILE *out = stdout;
	struct user_regs_struct regs;
	int status;
	int in_syscall = 0;
	enum tracked_syscall pending = TRACK_NONE;
	int seen = 0;
	char path[256];
	unsigned long dirfd = 0;
	unsigned long flags = 0;
	unsigned long fd = 0;
	unsigned long buf = 0;
	unsigned long nbytes = 0;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-a") == 0) {
			track_all = 1;
		} else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
			count = atoi(argv[++i]);
		} else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
			output = argv[++i];
		} else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
			pid = (pid_t)atoi(argv[++i]);
		} else if (argv[i][0] != '-' && pid == -1) {
			pid = (pid_t)atoi(argv[i]);
		} else {
			usage(argv[0]);
			return 1;
		}
	}

	if (pid <= 0 || count <= 0) {
		usage(argv[0]);
		return 1;
	}

	if (output != NULL) {
		out = fopen(output, "w");
		if (out == NULL) {
			perror(output);
			return 1;
		}
	}

	if (ptrace(PTRACE_ATTACH, pid, NULL, NULL) == -1) {
		perror("PTRACE_ATTACH");
		goto fail;
	}
	if (wait_stopped(pid, &status) == -1) {
		perror("waitpid(attach)");
		goto fail;
	}
	if (ptrace(PTRACE_SETOPTIONS, pid, NULL,
		   (void *)(uintptr_t)PTRACE_O_TRACESYSGOOD) == -1) {
		perror("PTRACE_SETOPTIONS");
		goto fail;
	}

	for (;;) {
		if (ptrace(PTRACE_SYSCALL, pid, NULL, NULL) == -1) {
			perror("PTRACE_SYSCALL");
			break;
		}
		if (wait_stopped(pid, &status) == -1) {
			perror("waitpid");
			break;
		}
		if (WIFEXITED(status) || WIFSIGNALED(status))
			break;
		if (!WIFSTOPPED(status))
			continue;

		if (WSTOPSIG(status) == (SIGTRAP | 0x80)) {
			if (ptrace(PTRACE_GETREGS, pid, NULL, &regs) == -1) {
				perror("PTRACE_GETREGS");
				break;
			}

			if (!in_syscall) {
				in_syscall = 1;
				pending = TRACK_NONE;
				switch (regs.orig_rax) {
				case __NR_openat:
					dirfd = regs.rdi;
					flags = regs.rdx;
					if (read_tracee_string(
						    pid, regs.rsi, path,
						    sizeof(path)) == 0)
						pending = TRACK_OPENAT;
					break;
				case __NR_read:
					if (track_all) {
						fd = regs.rdi;
						buf = regs.rsi;
						nbytes = regs.rdx;
						pending = TRACK_READ;
					}
					break;
				case __NR_write:
					if (track_all) {
						fd = regs.rdi;
						buf = regs.rsi;
						nbytes = regs.rdx;
						pending = TRACK_WRITE;
					}
					break;
				case __NR_close:
					if (track_all) {
						fd = regs.rdi;
						pending = TRACK_CLOSE;
					}
					break;
				default:
					break;
				}
			} else {
				int produced = 0;

				in_syscall = 0;
				if (pending == TRACK_OPENAT) {
					char flagbuf[256];

					format_open_flags(flags, flagbuf,
							  sizeof(flagbuf));
					if ((int32_t)(uint32_t)dirfd == AT_FDCWD) {
						fprintf(out,
							"openat(AT_FDCWD, \"%s\", %s) = %ld\n",
							path, flagbuf,
							(long)regs.rax);
					} else {
						fprintf(out,
							"openat(%ld, \"%s\", %s) = %ld\n",
							(long)(int32_t)(uint32_t)dirfd,
							path, flagbuf,
							(long)regs.rax);
					}
					produced = 1;
				} else if (pending == TRACK_READ) {
					fprintf(out,
						"read(%ld, 0x%lx, %lu) = %ld\n",
						(long)(int32_t)(uint32_t)fd, buf,
						nbytes, (long)regs.rax);
					produced = 1;
				} else if (pending == TRACK_WRITE) {
					fprintf(out,
						"write(%ld, 0x%lx, %lu) = %ld\n",
						(long)(int32_t)(uint32_t)fd, buf,
						nbytes, (long)regs.rax);
					produced = 1;
				} else if (pending == TRACK_CLOSE) {
					fprintf(out, "close(%ld) = %ld\n",
						(long)(int32_t)(uint32_t)fd,
						(long)regs.rax);
					produced = 1;
				}

				if (produced) {
					fflush(out);
					seen++;
					if (seen >= count) {
						(void)ptrace(PTRACE_DETACH,
							     pid, NULL, NULL);
						pending = TRACK_NONE;
						break;
					}
				}
				pending = TRACK_NONE;
			}
		}
	}

	if (out != stdout)
		fclose(out);
	if (seen == 0)
		return 1;
	return 0;

fail:
	if (out != stdout)
		fclose(out);
	return 1;
}
