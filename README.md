# 星绽 ptrace（比赛作品）

所谓 ptrace，是指内核向调试器提供的一组进程跟踪接口。本作品在星绽（Asterinas）内核上实现并验证这一机制，使 GDB、strace 等真实调试工具能够在 guest 中暂停目标进程、读取寄存器、设置断点并观察系统调用，以便对调试对象进行观察与修改。

- **演示视频**：<https://www.bilibili.com/video/BV1rUSFzVEza/>
- **设计文档**：[docs/ptrace-design.md](docs/ptrace-design.md)
- **Guest 内帮助**：在 guest 中运行 `ptrace-help`（英文 GDB/strace 快速手册）

**参赛信息**：项目名称 `asterinasptrace-hfut` ｜ 选题方向 `面向Rust OS的进程调试能力构建` ｜ 队伍 `CAS大法好队`（队伍 ID `T2026193599912773`）｜ 高校 `hfut`

## 开发方式

开发过程中，P1 使用 DSH（DeepSeek Harness）进行源码检索、上下文确认、方案可行性讨论、代码逻辑检查与测试回环分析；P2、P3 使用 GPT（OpenAI ChatGPT）辅助接口理解、实验设计、工具链与文档检查。相关建议均经小组讨论、源码核对和实际测试后由成员自行实现。详细说明与交互记录见 [docs/ai-usage.md](docs/ai-usage.md)。

## 评审导览

| 产出重点 | 本作品证据 |
|---|---|
| 工程实现 | [设计文档](docs/ptrace-design.md) §3–§5；`ptrace` 测试覆盖 17 个用例、142 条断言 |
| 真实工具可用 | GDB 17.2 与 strace 7.1 在 guest 内完成附着、断点、单步、寄存器读取、detach 与 `openat` 跟踪 |
| 正确性 | 24/24 负向用例通过；7/7 非祖先 `EPERM` 用例通过；与 Linux 差分 7 个对比点一致 |
| 类型安全 | A-lite 已接入真实 ptrace 调用；2 个 `trybuild` UI 负例与 2 个 `compile_fail` doctest 验证非法状态不可调用 |
| 差异化 | [设计文档](docs/ptrace-design.md) §6–§8：差分、性能、A-lite 与工具链闭环 |
| 演示 | README 中的演示视频；guest 内 `ptrace-help` |
| 复现 | [设计文档](docs/ptrace-design.md) §10 |

## 创新点与我们的不同

本作品不以“实现更多 ptrace request”作为唯一目标，而以“真实 GDB 与 strace 能否在 guest 中工作”作为验收标准。其创新之处不在于接口数量的简单增加，而在于使调试工具能够在星绽上完成实际工作，并以可检查的证据加以说明。

1. **真实工具验收（已落地）**：在 guest 内，GDB 17.2 已完成 attach → `break bump` → `continue` → `info registers` → `stepi` → `detach` 等操作；strace 7.1 能够以 `-p` 跟踪系统调用，并可通过 `strace -e trace=openat` 观察到 `openat`。本作品并不以仅运行单元测试或使用 QEMU gdbstub 作为验证手段。
2. **状态机不变量与负向测试（已落地）**：将 stop、resume、detach、wait 的非法组合写成 `debug_assert`（I1–I5），并配置 24/24 负向用例、7/7 非祖先 EPERM 用例，以及包含 17 个用例、142 条断言的 ptrace 测试套件。
3. **A-lite 类型状态调试库（已落地）**：以 `ptrace-rs` 将 attach、stop、detach 等阶段编码进 Rust 类型，并配置 `compile_fail` doctest 与 `trybuild` 独立编译失败测试；已接入真实 `PTRACE_ATTACH`、`waitpid`、`PTRACE_GETREGS`、`PTRACE_SINGLESTEP`、`PTRACE_CONT` 与 `PTRACE_DETACH`，正例覆盖 attach→wait→read_regs→single_step→detach 及 `continue_` 路径。
4. **与 Linux 的差分及性能比较（已落地）**：以同一份测试在 Linux 与星绽上分别运行，7 个对比点结果一致，并给出 attach 延迟、stop→cont 往返和 `PTRACE_SYSCALL` 跟踪开销 3 个指标。
5. **工具链闭环（已落地）**：自研 `ptrace_tracer` 用 `PTRACE_SYSCALL`、`PTRACE_GETREGS` 和 `PTRACE_PEEKDATA` 抓取 `openat`，并可用 `-a` 同时抓取 `read`、`write` 与 `close`，输出 strace 兼容日志，交给 `sctrace` 做离线规则检查；见 [toolchain_loop.md](docs/team/experiments/toolchain_loop.md)。

完整论证见 [docs/ptrace-design.md](docs/ptrace-design.md) 的“创新点”一节。

---

<p align="center">
    <img src="book/src/images/logo_en.svg" alt="asterinas-logo" width="620"><br>
    Toward a production-grade Linux alternative—memory safe, high-performance, and more<br/>
</p>

<p align="center">
    <a href="https://github.com/asterinas/asterinas/actions/workflows/test_x86.yml"><img src="https://github.com/asterinas/asterinas/actions/workflows/test_x86.yml/badge.svg?event=push" alt="Test x86-64" style="max-width: 100%;"></a>
    <a href="https://github.com/asterinas/asterinas/actions/workflows/test_aarch64.yml"><img src="https://github.com/asterinas/asterinas/actions/workflows/test_aarch64.yml/badge.svg?event=push" alt="Test aarch64" style="max-width: 100%;"></a>
    <a href="https://github.com/asterinas/asterinas/actions/workflows/test_riscv.yml"><img src="https://github.com/asterinas/asterinas/actions/workflows/test_riscv.yml/badge.svg?event=push" alt="Test riscv64" style="max-width: 100%;"></a>
    <a href="https://github.com/asterinas/asterinas/actions/workflows/test_loongarch.yml"><img src="https://github.com/asterinas/asterinas/actions/workflows/test_loongarch.yml/badge.svg?event=push" alt="Test loongarch64" style="max-width: 100%;"></a>
    <a href="https://github.com/asterinas/asterinas/actions/workflows/test_x86_tdx.yml"><img src="https://github.com/asterinas/asterinas/actions/workflows/test_x86_tdx.yml/badge.svg" alt="Test Intel TDX" style="max-width: 100%;"></a>
    <a href="https://github.com/asterinas/asterinas/actions/workflows/test_nixos_full.yml"><img src="https://github.com/asterinas/asterinas/actions/workflows/test_nixos_full.yml/badge.svg?event=schedule" alt="Test AsterNixOS (full)" style="max-width: 100%;"></a>
    <a href="https://asterinas.github.io/benchmark/x86-64/"><img src="https://github.com/asterinas/asterinas/actions/workflows/benchmark_x86.yml/badge.svg" alt="Benchmark x86-64" style="max-width: 100%;"></a>
    <a href="https://asterinas.github.io/benchmark/tdx/"><img src="https://github.com/asterinas/asterinas/actions/workflows/benchmark_x86_tdx.yml/badge.svg" alt="Benchmark Intel TDX" style="max-width: 100%;"></a>
    <br/>
</p>

**News:**
- 2026-10-13: Asterinas 0.19.0 is released, adding a DRM graphics subsystem, AArch64 as the fourth supported architecture, a Rust-native device model (`aster-device`), better guest-kernel support for secure containers, and the first self-hosted build of Asterinas on Asterinas NixOS. Read the [announcement](https://asterinas.github.io/2026/10/13/announcing-asterinas-0.19.0.html).

## Introducing Asterinas

The future of operating systems (OSes) belongs to Rust—a modern systems programming language (PL)
that delivers safety, efficiency, and productivity at once.
The open question is not whether OS kernels should transition from C to Rust,
but how we get there.

Linux follows an _incremental_ path.
While the Rust for Linux project has successfully integrated Rust as an official second PL,
this approach faces inherent friction.
As a newcomer within a massive C codebase,
Rust must often compromise on safety, efficiency, clarity, and ergonomics
to maintain compatibility with legacy structures.
And while new Rust code can improve what it touches,
it cannot retroactively eliminate vulnerabilities in decades of existing C code.

Asterinas takes a _clean-slate_ approach.
By building a Linux-compatible, general-purpose OS kernel from the ground up in Rust,
we are liberated from the constraints of a legacy C codebase—its interfaces, designs, and assumptions—and from the need to preserve historical compatibility for outdated platforms.
**Languages—including PLs—shape our way of thinking**.
Through the lens of a modern PL, Asterinas rethinks and modernizes the construction of OS kernels:

* **Modern architecture.**
  Asterinas pioneers the [_framekernel_](https://asterinas.github.io/book/kernel/the-framekernel-architecture.html) architecture,
  combining monolithic-kernel performance with microkernel-inspired separation.
  Unsafe Rust is confined to a small, auditable framework called [OSTD](https://asterinas.github.io/api-docs-nightly/ostd/),
  while the rest of the kernel is written in safe Rust,
  keeping the memory-safety TCB intentionally minimal.

* **Modern design.**
  Asterinas learns from Linux's hard-won engineering lessons,
  but it is not afraid to deviate when the design warrants it.
  For example, Asterinas improves the CPU scalability of its memory management subsystem
  with a novel scheme called [CortenMM](https://dl.acm.org/doi/10.1145/3731569.3764836).

* **Modern code.**
  Asterinas's codebase prioritizes safety, clarity, and maintainability.
  Performance is pursued aggressively, but never by compromising safety guarantees.
  Readability is treated as a feature, not a luxury,
  and the codebase is structured to avoid hidden, cross-module coupling.

* **Modern tooling.**
  Asterinas ships a purpose-built toolkit, [OSDK](https://asterinas.github.io/book/osdk/guide/index.html),
  to facilitate building, running, and testing Rust kernels or kernel components.
  Powered by OSTD,
  OSDK makes kernel development as easy and fluid as writing a standard Rust application, eliminating the traditional friction of OS engineering.

Asterinas aims to become **a production-grade, memory-safe Linux alternative**,
with performance that matches Linux—and in some scenarios, exceeds it.
The project has been under active development for four years,
supports 240+ Linux system calls,
and has launched an experimental distribution,
[Asterinas NixOS](https://asterinas.github.io/book/distro/index.html).

In 2026, our priority is to advance project maturity toward production readiness,
specifically targeting standard and confidential virtual machines on x86-64.
Looking ahead, we will continue to expand functionality and
harden the system for **mission-critical deployments**
in data centers, autonomous vehicles, and embodied AI.

## Getting Started

### Supported CPU Architectures

Asterinas targets modern, 64-bit platforms only.

A **development platform** is where you build and test Asterinas
(i.e., the host machine running the Docker-based development environment).

| Development Platform |
| -------------------- |
| x86-64               |
| ARM64                |

A **deployment platform** is a CPU architecture
that Asterinas can run on as an OS kernel.

| Deployment Platform | Tier   |
| ------------------- | ------ |
| x86-64              | Tier 1 |
| x86-64 (Intel TDX)  | Tier 2 |
| ARM 64              | Tier 2 |
| RISC-V 64           | Tier 2 |
| LoongArch 64        | Tier 3 |

Tier definitions:
- **Tier 1:** Fully supported and tested.
  CI runs the full test suite on every PR.
- **Tier 2:** Actively developed with basic functionality working.
  CI runs build checks and basic tests on a regular basis
  (per PR for RISC-V and nightly for Intel TDX),
  but the full test suite is not yet covered.
- **Tier 3:** Early-stage or experimental.
  The kernel can boot and perform basic operations,
  but CI coverage is limited and
  may not include automated runtime tests for every pull request.

### For End Users

We provide [Asterinas NixOS ISO Installer](https://github.com/asterinas/asterinas/releases)
to make the Asterinas kernel more accessible for early adopters and enthusiasts.
We encourage you to try out Asterinas NixOS and share feedback.
Instructions on how to use the ISO installer can be found [here](https://asterinas.github.io/book/distro/index.html#end-users).

**Disclaimer: Asterinas is an independent, community-led project.
Asterinas NixOS is _not_ an official NixOS project and has _no_ affiliation with the NixOS Foundation. _No_ sponsorship or endorsement is implied.**

### For Kernel Developers

Follow the steps below to get Asterinas up and running.

1. Download the latest source code on an x86-64 (or ARM64) Linux machine:

    ```bash
    git clone https://github.com/asterinas/asterinas
    ```

2. Run a Docker container as the development environment:

    ```bash
    docker run -it --privileged --network=host -v /dev:/dev -v $(pwd)/asterinas:/root/asterinas asterinas/dev:0.19.0-20261012
    ```

    Alternatively, if you use VS Code with the
    [Dev Containers](https://marketplace.visualstudio.com/items?itemName=ms-vscode-remote.remote-containers)
    extension, open the cloned folder and select "Reopen in Container".
    If you prefer Nix to Docker, enter the Nix development shell instead,
    as described in [Using Nix for Development](book/src/kernel/nix-development.md).

3. Inside the container,
go to the project folder (`/root/asterinas`) and run:

    ```bash
    make kernel
    make run_kernel
    ```

    This results in a VM running the Asterinas kernel with a small initramfs.

4. To install and test real-world applications on Asterinas,
build and run Asterinas NixOS in a VM:

    ```bash
    make nixos
    make run_nixos
    ```

    This boots into an interactive shell in Asterinas NixOS,
    where you can use Nix to install and try more packages.

## The Book

See [The Asterinas Book](https://asterinas.github.io/book/) to learn more about the project.

## License

Asterinas's source code and documentation primarily use the
[Mozilla Public License (MPL), Version 2.0](https://github.com/asterinas/asterinas/blob/main/LICENSE-MPL).
Select components are under more permissive licenses,
detailed [here](https://github.com/asterinas/asterinas/blob/main/.licenserc.yaml). For the rationales behind the choice of MPL, see [here](https://asterinas.github.io/book/index.html#licensing).
