# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 6: 调度器框架与调度算法（Round-Robin / Stride） |
| **小组成员** | 2412796-杨斯源（组长）、2413628-黄乐仁、2410868-孙锘梵 |
| **完成日期** | 待填写 |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2412796-杨斯源（组长） | 部分三：`schedule()` 重构、前序代码补回（`switch.S` / `pmm.c` / `vmm.c`）、功能模块一理解题、报告与收口 |
| 2413628-黄乐仁 | 部分一：功能模块一任务二（`interrupt_handler` 更新）+ 功能模块二 Round-Robin + 前序代码补回（`trapentry.S` / `trap.c` / `syscall.c`） |
| 2410868-孙锘梵 | 部分二：功能模块一任务一（`alloc_proc` 更新）+ 功能模块三 Stride + 前序代码补回（`proc.c` / `default_pmm.c`） |

实验报告如何分工？

报告的撰写按上表划分：各功能模块由其负责人撰写对应章节；实验环境、整体逻辑、总结与收获及 `prompt.md` 的汇总由部分三负责人负责；最后经统一校对格式与图片引用后提交。

---

## 一、实验目的

本实验的主要目的是：

1. **理解调度器框架**：掌握 `struct sched_class` 如何把"通用调度流程"与"具体调度策略"解耦，理解 `sched_init()` / `wakeup_proc()` / `schedule()` / `sched_class_proc_tick()` 在框架中的位置。
2. **实现 Round-Robin 调度**：在框架下实现入队、出队、选择下一个、时钟节拍五个接口，理解时间片耗尽如何触发重新调度。
3. **实现 Stride 调度**：理解 stride / pass 与优先级的关系，掌握用斜堆（`skew_heap`）实现优先队列，以及无符号整数溢出下的比较方法。
4. **理解调度与进程管理的衔接**：掌握 PCB 中调度相关字段的初始化与维护，以及时钟中断如何把节拍交给调度类。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2412796-杨斯源 | 待填写 | 待填写 | |
| 2413628-黄乐仁 | 待填写 | 待填写 | |
| 2410868-孙锘梵 | 待填写 | 待填写 | |

**运行环境：**

| 组件 | 版本 / 包名 |
|------|-------------|
| 操作系统 | 待填写 |
| 交叉编译器 | 待填写 |
| 模拟器 | 待填写 |
| 调试器 | 待填写 |

**本实验做的环境适配**（与 lab2~lab5 同源，已提交在 `code/` 内）：

| 位置 | 改动 | 原因 |
|---|---|---|
| `Makefile`、`tools/grade.sh` | `-device loader,file=...,addr=0x80200000` → `-kernel bin/ucore.img` | QEMU ≥ 8 自带 OpenSBI 为 fw_dynamic，跳转地址必须由 QEMU 告知，否则内核不执行 |
| `kern/init/entry.S` | 启动页表补回低 1G 恒等映射 | 打开分页瞬间 PC 仍在物理地址 `0x8020xxxx`，不映射会立即取指页错误 |
| `kern/mm/kmalloc.c` | `kva2page(kva)` → `kva2page((void *)kva)` | 新版 GCC 下 `-Wint-conversion` 直接报错 |
| `Makefile` | GDB 命令自动探测 `riscv64-unknown-elf-gdb` / `gdb-multiarch` | apt 仓库没有前者 |
| `tools/grade.sh` | 不设 GDB 断点，轮询串口日志、输出稳定后收尾 | 原脚本的断点地址按老平台约定推导，在 riscv64 上不可用 |

---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

> **待填写（负责人：杨斯源）**
> 建议围绕：本章把 lab5 里"写死在 `schedule()` 里的 FIFO"改造成"框架 + 调度类"。
> 主线：先补回前序代码 → 让 PCB 具备调度字段（`alloc_proc`）→ 让时钟中断把节拍交给调度类（`interrupt_handler`）→ 用 RR 跑通框架 → 用 Stride 替换策略并验证优先级比例。

### 3.2 功能的逐步实现

> **待填写（负责人：杨斯源）**
> 建议按"为什么是这个顺序"写：补回 → 框架准备（PCB 字段、时钟节拍）→ RR（最简策略，验证框架正确）→ Stride（复杂策略，验证可控性）→ 切换与验证。

---

## 四、实验内容与实现

### 前置：补回 lab2 ~ lab5 的代码

**负责人：** 全体（按前几次实验的原始分工）

本实验代码里有十一处标注了 lab2/lab3/lab4/lab5 的空缺；此外 **`kern/process/proc.c` 是整文件空壳**（只保留 `set_proc_name` / `get_pid` / `find_proc` 等辅助函数与 `lab6_set_priority`），需要把 lab5 的进程管理代码整体搬回后再做 lab6 更新。

| 位置 | 需要补回的内容 | 建议负责人 |
|---|---|---|
| `kern/mm/default_pmm.c` | lab2 的 Best-Fit 管理模块（`default_pmm_manager`） | 孙锘梵 |
| `kern/mm/pmm.c`（`page_init`） | lab2 的 `page_init()` | 杨斯源 |
| `kern/mm/pmm.c`（`page_insert/page_remove`） | lab4 的两个映射函数 | 杨斯源 |
| `kern/mm/pmm.c`（`copy_range`） | lab5 的 `copy_range()` | 杨斯源 |
| `kern/mm/vmm.c` | lab5 的 `dup_mmap()` | 杨斯源 |
| `kern/trap/trap.c` | lab3 的两个 handler、lab5 的 `exception_handler` | 黄乐仁 |
| `kern/trap/trapentry.S` | lab3 的 `__alltraps` 调用、lab5 的 `RESTORE_ALL` | 黄乐仁 |
| `kern/syscall/syscall.c` | lab5 的 `syscall()` 与九个 `sys_*`（本实验新增 `sys_gettime` / `sys_lab6_set_priority` 已提供） | 黄乐仁 |
| `kern/process/proc.c` | **整份** lab4/lab5 进程管理代码（`alloc_proc`/`proc_init`/`kernel_thread`/`do_fork`/`copy_mm`/`copy_thread`/`do_exit`/`do_yield`/`do_kill`/`do_wait`/`do_execve`/`load_icode`/`kernel_execve`/`init_main`/`user_main`/`proc_run`/`cpu_idle`） | 孙锘梵 |
| `kern/process/switch.S` | lab4 的 `switch_to` | 杨斯源 |
| `kern/schedule/sched.c` | lab4 的 `schedule()`（**本实验要按新框架重写**，见部分三） | 杨斯源 |

> 注意：lab5 分支的 `code/` 是完整的参考实现，可直接对照搬运；搬 `proc.c` 时保留 lab6 新增的 `lab6_set_priority()` 与 `KERNEL_EXECVE` 宏。

---

### 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2410868-孙锘梵（任务一）、2413628-黄乐仁（任务二）、2412796-杨斯源（理解题）

**任务一：更新 `alloc_proc()` 的调度字段**（`kern/process/proc.c`）

> **待填写（负责人：孙锘梵）**

**任务二：更新 `interrupt_handler()` 的时钟节拍**（`kern/trap/trap.c`）

> **待填写（负责人：黄乐仁）**

**任务三：理解题**（报告分析，6 小问）

> **待填写（负责人：杨斯源）**
> 1. `struct sched_class` 各函数指针的作用与调用时机，为什么要用函数指针解耦；
> 2. 比较 lab5 与 lab6 的 `struct run_queue`，说明为什么同时需要链表与斜堆；
> 3. `sched_init()` / `wakeup_proc()` / `schedule()` 在 lab6 中的变化；
> 4. 从内核启动到调度器初始化完成的流程，`default_sched_class` 如何接入；
> 5. 完整调度流程图（时钟中断 → `proc_tick` → `schedule()` → 调度类接口），`need_resched` 的作用；
> 6. 添加新调度算法（如 Stride）需要改哪些代码，框架为什么便于切换。

---

### 功能模块二：Round Robin 调度算法

**负责人：** 2413628-黄乐仁

**需要实现的函数（`kern/schedule/default_sched.c`）：**

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

**功能说明：** > **待填写（负责人：黄乐仁）**

**注意事项（指导书原文要点）：**

- 入队时若 `time_slice` 无效（<=0）要重置为 `rq->max_time_slice`，并维护 `proc->rq` 与 `rq->proc_num`。
- 出队要保持 `run_link`、`rq`、`proc_num` 三者一致；重复入队要能识别。
- `pick_next` 返回队首，空队列返回 `NULL`；**注意它不出队**（出队由 `schedule()` 负责）。
- `proc_tick` 递减时间片，减到 0 置 `need_resched`。
- 最后定义 `default_sched_class`（`name = "RR_scheduler"`），把五个函数接进去。

**验收标准：**

- `[Test RR Scheduler] PASS`
- `priority` 程序能在 RR 下运行（不要求优先级比例）

**最终提示词：** > **待填写：见 `report/prompt.md` 第一节「提示词 1」，并在此粘贴定稿原文。**

**实现迭代过程：** > **待填写（负责人：黄乐仁）**

---

### 功能模块三：Stride Scheduling 调度算法

**负责人：** 2410868-孙锘梵

**需要实现的函数（`kern/schedule/default_sched_stride.c`）：**

```c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);
```

**功能说明：** > **待填写（负责人：孙锘梵）**

**注意事项（指导书原文要点）：**

- `pass = BIG_STRIDE / priority`（优先级为 0 时按 1 处理），`stride += pass`。
- 每次 `pick_next` 选 stride 最小者并**立刻更新其 stride**。
- 比较函数必须处理 **32 位无符号溢出**：用带符号差值比较，`BIG_STRIDE = 0x7FFFFFFF`。
- 用 `skew_heap_insert/remove/init` 维护 `rq->lab6_run_pool`，同步 `proc_num`。
- 最后定义 `stride_sched_class`（`name = "stride_scheduler"`）；并在 `sched_init()` 中把 `sched_class` 切成它。

**验收标准：**

- `[Test Stride Scheduler] PASS`
- `priority` 程序的输出中，各子进程的 `acc` 大致与优先级成正比

**最终提示词：** > **待填写：见 `report/prompt.md` 第二节「提示词 1」，并在此粘贴定稿原文。**

**实现迭代过程：** > **待填写（负责人：孙锘梵）**

---

### 扩展练习（Challenge，选做）

> **待填写（负责人：全体，由部分三汇总）**
>
> 1. Challenge 1：在框架下实现 FIFO、SJF 等其他调度算法，并设计用例定量比较。
> 2. Challenge 2（不计成绩）：实现 Linux CFS。

---

## 五、测试与验证

**编译与运行（`make qemu`）：**

> **待填写（负责人：杨斯源）**

![make qemu 运行结果](./images/lab6_qemu.png)

**自动评分（`make grade`）：**

> **待填写（负责人：杨斯源）**

![make grade 评分结果](./images/lab6_grade.png)

---

## 六、实验总结与收获

### 对操作系统的理解

**1. 本实验中重要的知识点，及与 OS 原理中对应知识点的关系**

> **待填写（负责人：杨斯源）**：建议覆盖——调度器框架与策略解耦、时间片与抢占、就绪队列、优先级与公平性、Stride 的可控性、无符号溢出下的比较、优先队列。

**2. OS 原理中很重要、但本实验没有对应上的知识点**

> **待填写（负责人：杨斯源）**

### AI 协作开发的经验

> **待填写（负责人：杨斯源）**

---

## 七、提交前自检

- [ ] 十一处 lab2~lab5 代码已补回，全部 `lab6 functionN YOUR CODE` 已填并替换为学号
- [ ] `proc.c` 已恢复完整进程管理代码，且 `alloc_proc()` 初始化了全部调度字段
- [ ] `sched_init()` 已切换到 `stride_sched_class`
- [ ] `make` 编译通过且无警告
- [ ] `make grade` 通过（RR / Stride 两个测试都 PASS）
- [ ] 功能模块一的三道理解题已作答
- [ ] 全文无"待填写"；每个功能模块都有「最终提示词」与「实现迭代过程」
- [ ] `prompt.md` 三节齐全，迭代记录表已填
- [ ] `images/` 下截图齐全且为真实截图，路径为相对路径
- [ ] 成果在 `lab6` 分支，根目录只有 `code/` 与 `report/`
