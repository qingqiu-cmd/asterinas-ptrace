# P2 实验：GETREGSET / SETREGSET 的 iov_len 怎么算

> 代码：`regset_iovlen.c`（跑法见文件头）
> 实测环境：WSL2，`uname -r` = `6.6.87.2-microsoft-standard-WSL2`，2026-12-15

## 问题

`PTRACE_GETREGSET` / `PTRACE_SETREGSET` 的 `data` 指向一个 `struct iovec`：
`iov_base` 是缓冲区，`iov_len` 是“我准备了多大”。内核会怎么处理各种长度？

## 结果（NT_PRSTATUS，x86-64）

| iov_len | GETREGSET | 写回的 iov_len | SETREGSET |
|---|---|---|---|
| 0 | 成功，什么都不写 | 0 | 成功，什么都不改 |
| 8 | 成功，拷 8 字节 | 8 | 成功，只改第 1 个字 |
| 16 | 成功，拷 16 字节 | 16 | 成功 |
| 100 | **EINVAL**（不是 8 的倍数） | 100 | **EINVAL** |
| 104 | 成功，拷 104 字节 | 104 | 成功 |
| 200 | 成功，拷 200 字节 | 200 | 见下 |
| 215 / 217 | **EINVAL** | 原值 | **EINVAL** |
| 216 | 成功 | 216 | 成功（值合法时） |
| 4096 / 4200 | 成功，只拷 216 | 216 | 成功，只取 216 |

补充：

- `iov_base = NULL` 且 `iov_len = 216` → `EFAULT`；`iov_len = 0` 时 `NULL` 也成功。
- SETREGSET 里如果传入的寄存器值不合法（例如把 `cs`/`ss` 写成 0），
  返回 `EIO`——这不是长度问题，是 arch 层校验。
- 同机上 `NT_FPREGSET` 上限 512、`NT_X86_XSTATE` 上限 2688（由 CPU 决定），
  同样要求 8 的倍数，超长截断，短读按长度返回。

## 结论（写代码时照这个）

1. `iov_len % 8 != 0` → `EINVAL`；**8 的倍数这个检查是对的**（我们一开始以为
   Linux 不要求对齐，实验推翻了）。
2. `effective_len = min(iov_len, regset_size)`；
   GET 写回 `effective_len`，SET 只覆盖 `effective_len / 8` 个完整字。
3. 长度 0 要能成功。

## 对实现的影响

- `kernel/core/src/syscall/ptrace.rs` 的 GETREGSET/SETREGSET：
  保留对齐检查；把 216 换成 `size_of::<CUserRegsStruct>()`。
- 回归测试 `getregset_basic.c` 的用例直接来自上面这张表。
