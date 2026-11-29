# 代码导览 02 · 简化版：两个线程的时间线

> 如果你看 [CODE_TOUR_02.md](CODE_TOUR_02.md) 觉得绕，先读这一页。
> 这里只有**故事 + 表格 + 三个问题**，不抠代码细节。
> 读完再回去看 `ptrace/mod.rs`，会顺很多。

---

## 一句话

ptrace 的 stop 不是“睡一觉”，是 **T（tracee）和 R（tracer）之间的一次握手**。
代码之所以绕，是因为它写的是“两个人交替执行”，不是“一个函数从上到下”。

---

## 一、故事：8 步

1. T 在跑，R 调 `ATTACH`；
2. 内核在 T 身上记一笔：“R 在 trace 你”（`state.tracer = R`），把 T 放进 R 的名单；
3. 内核给 T 发 `SIGSTOP`；
4. T 收到信号，进入 `ptrace_stop`：
   - 在笔记本上写：“我因为 SIGSTOP 停了，这是我的寄存器快照”；
   - 打开门口的灯：`is_stopped = true`；
   - 按 R 的门铃（`SIGCHLD`）；
   - **自己去睡觉**。
5. R 被叫醒，`waitpid` 返回“T 停了，原因是 SIGSTOP”；
6. R 调 `GETREGS`，读 T 的笔记本（寄存器快照）；
7. R 调 `CONT`：
   - 在笔记本上写：“继续，顺便注入这个信号”；
   - 关灯：`is_stopped = false`；
   - 按 T 的门铃，把 T 叫醒。
8. T 醒来，看到灯关了，取走笔记本上的信号，继续跑。

---

## 二、时间线表

| # | T（tracee） | R（tracer） | 笔记本 `TraceeState` | 灯 `is_stopped` |
|---|---|---|---|---|
| 1 | 在跑 | `ATTACH` | `tracer=R` | false |
| 2 | 收到 SIGSTOP，进 `ptrace_stop` | 在 `waitpid` 里睡 | `signal=Pending(SIGSTOP)`；存寄存器 | false→**true** |
| 3 | 通知 R，然后睡 | 被唤醒，`wait` 返回 SIGSTOP | 不变 | true |
| 4 | 睡 | `GETREGS` | 读快照 | true |
| 5 | 睡 | `CONT`→`resume` | `signal=注入/清空` | true→**false** |
| 6 | 被叫醒，看到 false，取走 signal | `CONT` 返回 | `signal` 被取走 | false |
| 7 | 继续跑 | — | — | false |

**读代码时，任何一行都先问：这是第几步？**

---

## 三、`TraceeStatus` 为什么长这样

把 T 想成一间客房：

```
TraceeStatus
├── is_stopped: AtomicBool      ← 门口的“请勿打扰”灯
└── state: Mutex<TraceeState>   ← 房间里的笔记本（锁着）
```

| 字段 | 是什么 | 为什么独立 |
|---|---|---|
| `is_stopped` | 门口灯 | 睡觉循环反复检查它；**不能每次去抢笔记本的锁** |
| `state` | 笔记本 | signal、event、寄存器几个字段要**一起改**，需要锁保证一致性 |
| `Once` | 懒创建 | 大多数线程一辈子不被 trace，不必提前分配 |

> 如果 T 抱着笔记本睡觉，R 就写不了“继续”，T 永远醒不过来。
> 所以：**灯用原子，笔记本用锁；睡觉前先把笔记本放下。**

---

## 四、你实际需要懂到哪

**P1-1 不需要改 `do_ptrace_stop`。** 它是给 TRACEME 已经写好的机器。

ATTACH 只做四件事：

1. 按 `tid` 找 `Thread`；
2. 过权限门；
3. `attach_to`；
4. `enqueue_signal(SIGSTOP)`。

剩下的“停住 + 通知 + wait”由现成代码完成。
你对它的要求不是“会默写”，而是“**知道它在第几步做什么**，出问题能定位”。

---

## 五、三个“如果”（检验是否真懂）

先自己用故事推，再展开答案。

**1. 如果把 `is_stopped = true` 挪到“通知 R”之后，会怎样？**

<details>
<summary>答案</summary>

R 的 `wait` 先看灯，再看通知。灯还没亮时 R 可能回去继续睡，**漏掉这次 stop**。
所以必须“先开灯，再按门铃”。

</details>

**2. 如果删掉 `drop(state)`，会怎样？**

<details>
<summary>答案</summary>

T 睡觉时还抱着笔记本，R 的 `resume` 拿不到锁、写不了“继续”，
T **永远醒不过来**（死锁）。

</details>

**3. 如果 `ptrace_continue` 忘了 `wake_signalled_waker`，会怎样？**

<details>
<summary>答案</summary>

灯关了，但没人按门铃，T 还在睡，stop **结束不了**。

</details>

---

## 六、以后读这种并发代码的 5 个问题

1. 谁在等？
2. 等什么条件？
3. 谁改条件、谁叫醒？
4. 醒来之后，状态里的东西去哪了？
5. 这行代码是时间线的第几步？

> 不要按函数从上往下读；按**事件顺序**读。

---

## 七、回到详细版

- 逐段代码 + 行号：[CODE_TOUR_02.md](CODE_TOUR_02.md)
- 教材：[P1_GUIDE.md](P1_GUIDE.md) §7.2
- 状态机沙盒：[sandbox/ptrace-state-machine.html](sandbox/ptrace-state-machine.html)
