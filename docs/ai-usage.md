# AI 工具使用说明与交互记录

## 1. 说明范围

本说明记录星绽 ptrace 项目在设计与实现过程中使用大模型辅助工具的方式、场景、成果及人工复核情况。项目使用 AI 工具的目的，是提高源码检索、上下文确认、方案讨论、代码逻辑检查和测试回环分析的效率，而不是代替团队成员完成设计、编码和验证。

AI 工具给出的内容均作为候选材料使用。最终采用的设计、代码、测试、实验和文档，均由团队成员在小组讨论、源码核对以及实际构建和测试之后确认。

## 2. 工具与模型

| 工具 | 使用成员 | 模型及定位 | 主要用途 |
|---|---|---|---|
| DSH（DeepSeek Harness） | P1 | DeepSeek 系列模型；开发过程中的对话与辅助检查工具 | 任务拆分、上下文确认、代码检索、可行性讨论、代码逻辑检查、测试回环分析、文档整理 |
| GPT（OpenAI ChatGPT） | P2、P3 | GPT 系列模型；开发过程中的对话与辅助检查工具 | 接口与 ABI 理解、实验与测试设计、工具链分析、文档校对 |

工具名称和模型系列按团队实际使用情况记录；具体会话版本以各成员当时使用的账号环境为准。

## 3. 使用原则

团队对 AI 工具的使用遵循以下原则。

1. **先定义问题，再询问工具。** 询问前明确当前任务、相关文件、已知约束和需要验证的问题，避免以笼统请求替代对源码的理解。
2. **先查源码和 Linux 行为，再接受结论。** AI 给出的语义解释、代码位置和候选方案，必须与仓库源码、Linux 行为或实际实验结果核对。
3. **小组讨论后决定。** AI 建议由团队成员讨论后取舍；最终采用的设计和实现由成员完成，不由工具自动提交。
4. **测试和实验作为最终依据。** 涉及状态迁移、寄存器布局、权限判断、性能数据和工具兼容性的结论，均以构建、回归测试或 guest 内实验的结果为准。
5. **保留人工责任。** 代码、测试、文档和提交信息由团队成员负责；AI 输出不构成未经复核的结论。

## 4. 典型交互记录

以下按任务整理 AI 参与的主要场景。记录内容包括询问重点、AI 提供的帮助、团队决策和最终验证证据，属于任务级交互摘要。

### 场景 1：项目范围拆解与职责划分（2026-11-28）

**使用工具**：DSH（P1）、GPT（P2/P3）。

**询问重点**：在 GDB 与 strace 的实际需求下，哪些内核能力必须先实现；三人的工作应如何按代码层次拆分；哪些能力可以暂缓。

**AI 帮助**：提供需求拆解候选项，列出 ATTACH、DETACH、GETREGSET、SYSCALL、权限检查和测试工具之间的依赖关系，并建议按“内核主干、寄存器 ABI、工具与证据”三条线分工。

**团队处理**：团队结合仓库基线和比赛时限，讨论后确定 P1、P2、P3 的职责边界和接口归属；对 AI 提出的范围外能力（SEIZE/INTERRUPT、clone 事件等）明确不纳入本轮实现。

**落地与证据**：`PROJECT_JOURNAL.md` 的过程索引、设计文档 §2 的基线审计与 §8 的创新点。

### 场景 2：ATTACH 状态与代码定位（2026-11-29）

**使用工具**：DSH（P1）。

**询问重点**：`PTRACE_ATTACH` 时 `tracees` 表、`SIGSTOP` 投递和 `wait` 的先后关系；从 tid 查找线程、判断“已被跟踪”以及避免残留停止状态的实现位置。

**AI 帮助**：整理 Linux ATTACH/SIGSTOP/wait 的语义说明，定位 `sys_ptrace`、`do_ptrace_attach`、`do_ptrace_stop`、`wait_ptrace_stopped` 等相关函数，并提示先登记跟踪关系再发送停止信号的顺序问题。

**团队处理**：团队对照内核源码确认调用链，讨论后实现 ATTACH 最小闭环，并保留 `wait` 只读取已经发生停止的语义，不把 `wait` 误当成“触发停止”。

**落地与证据**：`test/initramfs/src/regression/process/ptrace/attach_basic.c`；设计文档 §4.1；提交 `01eaed593`。

### 场景 3：权限模型与 Yama 负向测试（2026-12-15）

**使用工具**：DSH（P1）。

**询问重点**：capability 与 Yama 的检查顺序；非祖先 tracer 在什么条件下应得到 `EPERM`；测试如何处理不可逆的 scope 限制，以及哪些 scope 只能跳过。

**AI 帮助**：解释 capability LSM 与 Yama scope 0/1/2/3 的关系，提供非祖先 attach 负向场景的候选设计，并提示 scope=3 的不可逆性会污染后续测试。

**团队处理**：团队核对 `check_alien_access_from` 的实现，最终加入降权后的非祖先 attach 用例；对 scope=3 只做跳过说明，不主动设置。

**落地与证据**：`test/initramfs/src/regression/process/ptrace/negative.c`；设计文档 §4.5；非祖先 EPERM 用例 7/7，负向用例 24/24。

### 场景 4：GETREGSET、寄存器布局与长度语义（2026-12-15）

**使用工具**：GPT（P2 设计，P1 复核）。

**询问重点**：`NT_PRSTATUS` 的字段顺序与 216 字节布局；`iov_len` 在过小、恰好和过大时的返回值与写回值；`NT_FPREGSET`、`NT_X86_XSTATE` 与 FPU 快照的对应关系。

**AI 帮助**：列出 `user_regs_struct` 字段和寄存器 ABI 的候选映射，提示 `iov_len` 必须经过长度约束，提供寄存器与 FPU 实验的观察项目。

**团队处理**：团队没有直接采用候选映射，而是使用 `regset_iovlen`、`regset_fpu` 等实验程序在 Linux 与星绽上对照，确认字段、长度和 errno 后再完善实现。

**落地与证据**：`docs/team/experiments/regset_iovlen.md`、`docs/team/experiments/regset_fpu.md`；设计文档 §4.3；提交 `d8ac15dbf`、`b2f3ffd8d`。

### 场景 5：GDB/strace 真实工具与停止语义（2026-12-15）

**使用工具**：GPT（P3 工具环境，P1 复核）。

**询问重点**：`PTRACE_O_TRACESYSGOOD` 打开后 `wait` 状态如何表示 syscall 停；GDB 的 attach、断点和单步如何依赖这些停止状态；initramfs 中需要准备哪些工具。

**AI 帮助**：整理 `SIGTRAP | 0x80` 的等待状态与 `GETSIGINFO` 的关系，给出 initramfs 中 GDB、strace 与目标程序的准备清单，并提示现场演示的失败兜底。

**团队处理**：团队把 GDB、strace 和目标程序加入回归 initramfs，实际在 guest 中完成 attach、断点、单步、寄存器查看和 `openat` 跟踪；AI 的候选说明只用于核对检查项。

**落地与证据**：`test/initramfs/nix/initramfs.nix`、`test/initramfs/src/regression/process/ptrace/debugger.c`；设计文档 §6；提交 `902d46c7b`。

### 场景 6：负向测试组合与检查回环（2026-12-15 至 2026-12-20）

**使用工具**：GPT（P3 测试设计，P1 复核）。

**询问重点**：在 ATTACH、DETACH、GETREGS、SETOPTIONS、非主线程 tracer 等操作中，哪些非法组合应当返回 `EINVAL`、`ESRCH` 或 `EPERM`；如何用有限的用例覆盖主要非法路径。

**AI 帮助**：提供非法状态转换和非 tracer 操作的候选用例清单，帮助把“错误码”与“等待状态”分开检查，并建议保留负向测试的稳定复现条件。

**团队处理**：团队依据内核实际状态机和 Linux 行为筛选候选项，最终形成 24 个负向用例；对新增的非主线程 tracer 限制补充专门用例，随后在 guest 中重复运行确认。

**落地与证据**：`negative.c` 24/24；设计文档 §4.5；提交 `a7a18f223` 等。

### 场景 7：锁顺序与代码逻辑检查（2026-11-29 至 2026-12-15）

**使用工具**：DSH（P1）。

**询问重点**：attach、detach、wait、stop 路径是否存在锁顺序反转或竞态；多个请求并发时 `is_stopped` 与 `TraceeState` 两个状态来源如何保持一致；哪些检查适合写成调试断言。

**AI 帮助**：提供锁顺序、错误码、竞态窗口和不变量检查的候选清单，建议把关键约束写成 `debug_assert` 并在注释中标明保护关系。

**团队处理**：团队逐条核对调用路径，确定 `tracer.tracees → tracee.tracee_status` 的统一锁顺序，加入 I1–I5 五条调试不变量，并由回归和负向测试验证。

**落地与证据**：设计文档 §4.5、§5；提交 `b7de49649`；全量回归通过。

### 场景 8：差分矩阵与性能实验（2026-12-20 至 2026-12-21）

**使用工具**：GPT（P2 实验设计，P1 复核）。

**询问重点**：Linux 与星绽之间应比较哪些 ptrace 行为；QEMU 环境下哪些性能指标可测、哪些测量容易受调度和模拟开销影响；如何记录波动。

**AI 帮助**：建议从请求返回值、errno、等待状态和恢复行为设计对比表，提示性能数据应区分多次运行、单次运行和 guest 模拟开销，避免把 QEMU 结果当作硬件绝对性能。

**团队处理**：团队确定 7 个对比点和 attach 延迟、stop→cont 往返、`PTRACE_SYSCALL` 跟踪开销 3 个指标；在 Linux 与 Asterinas 上分别运行，并将样本数和波动写入文档。

**落地与证据**：`diff_matrix.c`、`perf_bench.c`；`docs/team/experiments/diff_matrix.md`、`docs/team/experiments/perf.md`；设计文档 §6、§7；提交 `e94aaadc5`。

### 场景 9：A-lite 类型状态调试库（2026-12-20 至 2026-12-21）

**使用工具**：GPT（P3 设计，P1 集成复核）。

**询问重点**：如何用 Rust 类型表达 `Attached`、`Waiting`、`Detached` 等阶段；哪些非法调用应编译失败；如何把类型状态 API 与真实 `PTRACE_ATTACH`、`waitpid`、`PTRACE_GETREGS`、`PTRACE_SINGLESTEP`、`PTRACE_CONT`、`PTRACE_DETACH` 连接。

**AI 帮助**：提出类型状态和转移接口的候选设计，列出 compile_fail/trybuild 负例的想法，并建议把 `detach` 设计为消费型方法、随状态变化限制可用操作。

**团队处理**：团队确定 A-lite 的公开 API 和工作方式，由 P3 实现真实 ptrace 调用，随后加入 `trybuild` 负例和正例子进程测试；AI 给出的候选接口未直接作为最终 API，团队按错误处理、状态消费和测试可读性做了取舍。

**落地与证据**：`tools/ptrace-rs/`；`docs/team/experiments/ptrace_rs.md`；设计文档 §8.1；提交 `c3c9913bf`、`a092658e0`。

### 场景 10：工具链与 sctrace 接口（2026-12-21）

**使用工具**：DSH（P1）、GPT（P3 复核）。

**询问重点**：`sctrace` 的离线输入需要什么样的日志格式；`open_and_openat.scml` 对应的路径和匹配方式；自研 tracer 如何在不跟随 fork/clone 的前提下提供可解析输出。

**AI 帮助**：帮助分析 `sctrace` 的输入约定和 SCML 用法，整理 strace 兼容行的关键字段，并建议把“单进程、openat、固定目标程序”作为最小验证范围。

**团队处理**：团队实现 `ptrace_tracer`、`tracee_openat` 和 `toolchain_demo.sh`，先在 guest 中验证 `openat`，再将日志交给 `sctrace`；后续扩展 `read`、`write`、`close` 时保持原有最小范围不变。

**落地与证据**：`docs/team/experiments/toolchain_loop.md`；`test/initramfs/src/regression/process/ptrace/ptrace_tracer.c`、`toolchain_demo.sh`；设计文档 §8.3；提交 `1cf0c5c62`、`a092658e0`。

### 场景 11：全量回归故障定位（2026-12-21）

**使用工具**：DSH（P1）。

**询问重点**：`make run_kernel AUTO_TEST=regression` 在 exfat 挂载处返回 `EINVAL` 时，应优先排查内核代码、测试程序还是构建生成物。

**AI 帮助**：建议按照“确认复现、检查测试数据镜像、核对文件系统格式、比较改动范围”的顺序排查，并提示不要通过修改测试或放入 blocklist 来掩盖环境问题。

**团队处理**：团队检查 `test/initramfs/build/exfat.img`，发现生成文件为全零，重新生成有效 exFAT 镜像后再次运行全量回归；最终输出 `All regression tests passed.`。

**落地与证据**：`PROJECT_JOURNAL.md` 的 12/21 记录；设计文档 §10；提交 `2557ded2c`。

## 5. 成果归属与人工复核

AI 工具在本项目中的主要成果是提供以下辅助材料：

- 任务拆分、问题清单和依赖关系；
- Linux 语义与源码位置的候选解释；
- 代码逻辑检查清单；
- 测试用例候选、实验指标和排障顺序；
- 文档结构和文字校对。

这些材料被团队用于讨论、核对和试验，但没有直接替代最终实现。内核代码由成员在理解状态机和约束后编写，测试程序由成员在 Linux 与星绽上反复运行后确认；AI 建议与源码、测试结果不一致时，以实际源码和实验为准。

## 6. 交互记录与原始材料

本文按任务记录了每次交互的询问重点、AI 帮助、团队决策和验证证据，属于面向评阅的交互摘要。完整逐字会话由团队成员保留；如组委会要求补充原始记录，可在不涉及个人隐私和账号信息的前提下提供。

本文件未收录完整的内部提示词库。团队早期使用的角色提示词模板保存在历史记录中；本文只保留能够说明交互方式和人工约束的代表性提问规则。

## 附录：代表性提问规则（节选）

以下是项目过程中使用过的代表性提问要求：

> “请先问我思路，不要一上来给完整实现。”

> “每个结论标出源码文件和行号；不确定就明确说明，不要编造 API 或 Linux 语义。”

> “请按顺序回答：最可能的三个原因、每个原因对应的验证命令、最小修复及其不影响其他功能的理由。”

> “请按六项检查 diff：是否新增 unsafe、是否绕过权限检查、是否有锁顺序或竞态问题、是否修改他人负责的文件、错误码是否符合 Linux、是否有对应测试。”
