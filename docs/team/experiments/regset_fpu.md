# P2 实验：FPU 盒子（NT_FPREGSET / NT_X86_XSTATE）

> 代码：`regset_fpu.c`
> 实测环境：WSL2，`uname -r` = `6.6.87.2-microsoft-standard-WSL2`，2026-12-15

## 结果

| iov_len | NT_FPREGSET（GET） | NT_X86_XSTATE（GET） |
|---|---|---|
| 0 | 成功，len=0 | 成功，len=0 |
| 8 | 成功，len=8 | 成功，len=8 |
| 100 | **EINVAL** | **EINVAL** |
| 104 | 成功，len=104 | 成功，len=104 |
| 512 | 成功，len=512 | 成功，len=512 |
| 832 | 成功，len=512（截断） | 成功，len=832 |
| 1024 | 成功，len=512（截断） | 成功，len=1024 |
| 2688 | 成功，len=512（截断） | 成功，len=2688 |
| 4096 | 成功，len=512（截断） | 成功，len=2688（截断） |
| 8192 | 成功，len=512（截断） | 成功，len=2688（截断） |

## 结论

1. 两个 FPU regset 和 `NT_PRSTATUS` 一样：`iov_len` 必须是 8 的倍数，否则 `EINVAL`。
2. `NT_FPREGSET`（传统 FXSAVE 格式）固定上限 **512** 字节。
3. `NT_X86_XSTATE` 的大小**由 CPU 决定**：本机 2688 字节；实现里取
   `FpuContext::as_bytes().len()`（Asterinas 用 CPUID 的 XSAVE 大小，最大与 FXSAVE 取大）。
4. 超长截断并写回实际长度；短读按长度返回；0 长度成功。
5. `SETREGSET` 对 XSTATE 同样按长度截断/短写；值是否合法由 arch 层判断
   （Linux 上非法 xstate_bv 可能返回 EIO）。

## 对实现的影响

- 状态层：`TraceeState` 保存 `FpuContext`（stop 时 `supp.fpu().get()`，
  继续时 `supp.fpu().set(...)`；被 SIGKILL 打断时清空）。
- **detach 时不要清**：detach 唤醒 tracee 后会走 `do_ptrace_stop` 的收尾，
  那里会 `take()` 这份快照并恢复；提前清会 `unwrap` panic。
- syscall 层：`NT_FPREGSET` 把可用长度截到 512；`NT_X86_XSTATE` 用实际大小；
  两者共用 8 字节对齐检查与 `iov_len` 写回逻辑。
