# P3-1 attach_basic 验证报告

## 目标
验证 P1 实现的 `PTRACE_ATTACH` 及寄存器快照在 Asterinas 内核中能正常工作。

## 验证环境
- 宿主机：WSL2 / Docker 容器
- 测试程序：`test/initramfs/src/regression/process/ptrace/attach_basic.c`
- 编译方式：`gcc -static`（静态编译，避免 guest 内缺少动态库）

## 执行步骤
1. 在容器内编译：`gcc -static test/initramfs/src/regression/process/ptrace/attach_basic.c -o /tmp/attach_basic`
2. 将二进制拷入 initramfs：`cp /tmp/attach_basic test/initramfs/etc/`
3. 运行 `make run_kernel` 进入 guest。
4. 在 guest 内手动执行：`/etc/attach_basic`

## 测试结果
```text
test_attach_basic: `fork()` passed [got Success]
test_attach_basic: `fork()` passed [got Success]
test_attach_basic: `ptrace(PTRACE_ATTACH, pid, 0, 0)` passed [got Success]
test_attach_basic: `waitpid(pid, &status, 0)` passed [got Success]
test_attach_basic: `ptrace(PTRACE_GETREGS, pid, 0, &regs)` passed [got Success]
test_attach_basic: `regs.rip != 0` passed [got Success]
test_attach_basic: `kill(pid, 9)` passed [got Success]
test_attach_basic: `waitpid(pid, &status, 0)` passed [got Success]
test_attach_basic summary: 7 tests passed, 0 tests failed