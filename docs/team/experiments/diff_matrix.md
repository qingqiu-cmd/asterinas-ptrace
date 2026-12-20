# P2 ptrace 差分矩阵

## 环境
### Linux 对照组
- 环境：Docker 容器（osdk-dev 镜像），宿主机 WSL2 内核
- uname -a: Linux pp 6.18.58.1-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC Tue Oct 27 00:24:11 UTC 2026 x86_64 x86_64 x86_64 GNU/Linux
- CPU: 13th Gen Intel(R) Core(TM) i9-13980HX, 32 CPUs, x86_64
- yama ptrace_scope: 1
- 编译命令：gcc -static -O2 -o /tmp/diff_matrix test/initramfs/src/regression/process/ptrace/diff_matrix.c
- 运行命令：/tmp/diff_matrix

### Asterinas (QEMU)
- QEMU 启动参数：make run_kernel ENABLE_REGRESSION_TEST=true
- CPU：QEMU x86_64 guest
- 编译/运行命令：make run_kernel ENABLE_REGRESSION_TEST=true；guest 内 /test/process/ptrace/diff_matrix

## 结果对比表
| 场景 | 输入 | Linux ret/errno/wait | Asterinas ret/errno/wait | 是否一致 | 备注 |
|---|---|---|---|---|---|
| A attach self | | ret=-1 errno=1 (EPERM) | ret=-1 errno=1 (EPERM) | 一致 | |
| B attach already traced | | 第一次 ret=0；第二次 ret=-1 errno=1 (EPERM) | first_ret=0 first_errno=0；second_ret=-1 second_errno=1 | 一致 | |
| C attach nonexistent tid | | ret=-1 errno=3 (ESRCH) | ret=-1 errno=3 (ESRCH) | 一致 | |
| D detach untraced | | ret=-1 errno=3 (ESRCH) | ret=-1 errno=3 (ESRCH) | 一致 | |
| E GETREGSET iov_len=100 | | ret=-1 errno=22 (EINVAL)，iov_len=100 | ret=-1 errno=22 (EINVAL)，iov_len=100 | 一致 | 与手册 §2.2 描述不一致，以实测为准 |
| E GETREGSET iov_len=8 | | ret=0，iov_len=8 | ret=0，iov_len=8 | 一致 | |
| E GETREGSET iov_len=104 | | ret=0，iov_len=104 | ret=0，iov_len=104 | 一致 | |

## 原始输出
### Linux
```text
A_attach_self ret=-1 errno=1 wait_status=0x0 WIFSTOPPED=0 WSTOPSIG=-1 iov_len=0
B_attach_already_traced first_ret=0 first_errno=0 second_ret=-1 second_errno=1
C_attach_nonexistent ret=-1 errno=3 wait_status=0x0 WIFSTOPPED=0 WSTOPSIG=-1 iov_len=0
D_detach_untraced ret=-1 errno=3 wait_status=0x0 WIFSTOPPED=0 WSTOPSIG=-1 iov_len=0
E_tracee_stopped ret=0 errno=0 wait_status=0x137f WIFSTOPPED=1 WSTOPSIG=19 iov_len=0
E_getregset_len_100 ret=-1 errno=22 wait_status=0x0 WIFSTOPPED=0 WSTOPSIG=-1 iov_len=100
E_getregset_len_8 ret=0 errno=0 wait_status=0x0 WIFSTOPPED=0 WSTOPSIG=-1 iov_len=8
E_getregset_len_104 ret=0 errno=0 wait_status=0x0 WIFSTOPPED=0 WSTOPSIG=-1 iov_len=104