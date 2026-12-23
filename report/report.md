# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 6: 调度器框架与调度算法（Round-Robin / Stride） |
| **小组成员** | 2412796-杨斯源（组长）、2413628-黄乐仁、2410868-孙锘梵 |
| **完成日期** | 2026-12-23 |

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
| 2412796-杨斯源 | Claude Code（终端 Agent） | DeepSeek V4 Flash | |
| 2413628-黄乐仁 | Claude Code（终端 Agent） | DeepSeek V4 Flash | |
| 2410868-孙锘梵 | DeepSeek Harness | DeepSeek v4.1-Flash | |

**运行环境：**

| 组件 | 版本 / 包名 |
|------|-------------|
| 操作系统 | Ubuntu 24.04.5 LTS（WSL2） |
| 交叉编译器 | `riscv64-unknown-elf-gcc` 15.1.0 |
| 模拟器 | `qemu-system-riscv64` 8.2.2（apt 包 `qemu-system-misc`，自带 OpenSBI v1.3） |
| 调试器 | `gdb-multiarch` 15.1 |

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

本章要解决的问题是：**把 lab5 里"写死在 `schedule()` 中的 FIFO 调度"改成"调度器框架 + 可替换的调度类"**，并在这个框架上实现两种调度算法——时间片轮转（RR）与步进调度（Stride）。

**第一条线索是"解耦"——调度流程与调度策略分开。** lab5 的 `schedule()` 直接遍历 `proc_list` 找一个 `PROC_RUNNABLE` 的进程，选谁、怎么排全写在函数里。lab6 引入 `struct sched_class`，用五个函数指针（`init` / `enqueue` / `dequeue` / `pick_next` / `proc_tick`）描述一个调度算法；`sched.c` 只负责"何时调用这些接口"（入队、选、出队、切换），至于"怎么选"由具体的调度类决定。于是加入一种新算法只需要实现一个 `sched_class`，框架一行不动。

**第二条线索是"框架的运行队列与 PCB 字段"。** 框架引入了 `struct run_queue`：里面既有链表头 `run_list`（RR 用），也有斜堆指针 `lab6_run_pool`（Stride 用）；PCB 也新增了 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`。`alloc_proc()` 必须在创建进程时把这几个字段初始化好，否则调度类第一次入队就会踩到未初始化的链表/斜堆节点。

**第三条线索是"时钟节拍如何驱动调度"。** lab5 的时钟中断只做 `ticks++`；lab6 要求时钟分支调用 `sched_class_proc_tick(current)`：当前进程不是 `idleproc` 时交给调度类的 `proc_tick` 扣时间片、减到 0 置 `need_resched`；是 `idleproc` 时直接置 `need_resched`。这样"时间片用完该换谁"仍由调度类决定，中断处理本身不掺任何算法。

**第四条线索是"两种算法的递进"。** 先做 RR：它只用链表、逻辑最直白，用来验证框架的五个接口是否接通（入队、出队、选、时间片）。再做 Stride：它按"优先级越高、步长越小、被选中越频繁"的规则分配 CPU 时间，用斜堆当优先队列、用带符号差值比较处理 32 位无符号回绕；最后把 `sched_init()` 的 `sched_class` 切成 `stride_sched_class`，让 `priority` 程序验证"CPU 时间与优先级成正比"。

整章的调用链可以概括为：

```
sched_init(): sched_class = &stride_sched_class; rq->max_time_slice = MAX_TIME_SLICE; sched_class->init(rq)
       ↓
时钟中断: trap → interrupt_handler(IRQ_S_TIMER) → clock_set_next_event → sched_class_proc_tick(current)
       ↓                                                  ├─ current != idleproc → sched_class->proc_tick → 时间片--，到 0 置 need_resched
       ↓                                                  └─ current == idleproc → 直接置 need_resched
trap 返回前: current->need_resched → schedule()
       ↓
schedule(): 关中断 → 清 need_resched → 若 current 可运行则 sched_class_enqueue(current)
        → next = sched_class_pick_next() → sched_class_dequeue(next)
        → next 为空则 next = idleproc → proc_run(next) → switch_to(next)
```

### 3.2 功能的逐步实现

本章按如下顺序逐步实现，每一步都为下一步提供前提：

1. **先补回 lab2~lab5 的代码。**
   → 为什么最先做？本实验的骨架把前几次实验的代码都挖空了，其中 `proc.c` 是**整文件空壳**（只剩辅助函数与 `lab6_set_priority`）。不补回则编译都过不去：`page_init`、`page_insert`、`copy_range`、`syscall`、`trap` 的 handler 都是后面所有运行路径的依赖。

2. **让 PCB 具备调度字段**（`alloc_proc()` 的 lab6 更新）。
   → 为什么先做这个？调度类操作的最小对象就是 PCB；`rq` / `run_link` / `time_slice` / `lab6_run_pool` / `lab6_stride` / `lab6_priority` 不初始化，调度类一入队就会读到垃圾值。

3. **让时钟中断把节拍交给调度类**（`interrupt_handler()` 的 lab6 更新）。
   → 为什么接着做？调度依赖时间片消耗；在中断里调用 `sched_class_proc_tick(current)` 才能让"时间片用完 → `need_resched` → 返回时 `schedule()`"这条链转起来，而且把具体算法留给调度类。

4. **把 `schedule()` 按框架重写**。
   → 为什么在写调度类之前做？这是框架的"主干"：它决定什么时候入队/出队/选谁/切谁。旧的 lab5 版本直接遍历 `proc_list`，完全绕过了 `sched_class`——不改它，后面写的 RR/Stride 根本不会被调用。

5. **实现 Round-Robin 调度类**（`RR_init/enqueue/dequeue/pick_next/proc_tick` + `default_sched_class`）。
   → 为什么先做 RR？它只需要一条链表、逻辑最简单，正好用来验证框架的五个接口和"入队-选择-出队-时间片"的闭环是否接通；通过测试后再做更复杂的算法，出问题时更容易判断是框架还是算法。

6. **实现 Stride 调度类**（六个函数 + `stride_sched_class`），并在 `sched_init()` 中把 `sched_class` 切成它。
   → 为什么最后做？Stride 不仅要正确选进程，还要处理优先级、`pass` 计算和 32 位无符号回绕；它复用前面已经验证过的框架接口，只需要把"怎么选"换成斜堆即可。

7. **验证**：`make grade` 注入两个调度器自测（RR、Stride 各 10 分）并运行 `priority` 程序（30 分）+ 内核自检（10 分），共 60 分。
   → 为什么这样安排？失败点自然收敛：自测挂说明调度类接口有问题，`priority` 挂说明整个调度链路或切换有问题。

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

本任务分两步：先补回 lab5 的进程管理代码，再完成 lab6 对 `alloc_proc()` 的更新。

1. **补回 `proc.c`**（整文件）：lab6 的骨架只保留了 `set_proc_name` / `get_proc_name` / `set_links` / `remove_links` / `get_pid` / `hash_proc` / `unhash_proc` / `find_proc` / `setup_kstack` / `put_kstack` / `setup_pgdir` / `put_pgdir` 等辅助函数、`KERNEL_EXECVE*` 宏与 `lab6_set_priority()`。从 lab5 分支搬回 `alloc_proc`、`proc_init`、`proc_run`、`cpu_idle`、`kernel_thread`、`copy_mm`、`copy_thread`、`do_fork`、`do_exit`、`do_yield`、`do_kill`、`do_wait`、`do_execve`、`load_icode`、`kernel_execve`、`user_main`、`init_main`，保留原有的 `//labN` 注释与 `#ifdef TEST` 分支。
2. **`alloc_proc()` 的 lab6 更新**：在 lab5 原有字段初始化之后追加：

```c
proc->rq = NULL;
list_init(&proc->run_link);
proc->time_slice = 0;
skew_heap_init(&proc->lab6_run_pool);
proc->lab6_stride = 0;
proc->lab6_priority = 1;
```

设计理由：`memset` 清零后仍需显式初始化链表/斜堆节点——`list_init(&run_link)` 让节点成为自环的空链表节点（RR 调度类用 `run_link`），`skew_heap_init()` 把斜堆三指针置空（Stride 调度类用 `lab6_run_pool`）；`lab6_priority=1` 是默认优先级（`lab6_set_priority(0)` 也按 1 处理，避免除零），`lab6_stride=0` 让新进程的初始 stride 相同，`time_slice=0` 表示尚未分配时间片（入队时由调度类补成 `max_time_slice`），`rq=NULL` 表示不在任何就绪队列。这里只初始化，不调用入队/唤醒；进程何时入队由 `kernel_thread`/`do_fork` 之后的调度路径负责。

**验收：** 由 `make grade` 的 RR/Stride 调度器自测与 `priority` 程序间接验证（需部分一、部分三代码就绪）。

**最终提示词：** 见 [`report/prompt.md`](./prompt.md) 第二节「提示词 0」；**实现迭代过程**见该节及 `prompt.md` 第四节第 3 条。

**任务二：更新 `interrupt_handler()` 的时钟节拍**（`kern/trap/trap.c`）

**负责人：** 2413628-黄乐仁

先对照 lab5 补回 `exception_handler()`，并补回 `trapentry.S`（`RESTORE_ALL` 的 sscratch 维护与 `__alltraps` 的 `mv a0, sp; jal trap`）、`syscall.c`（九个 `sys_*` 与 `syscall()`，保留 lab6 已给的 `sys_gettime` / `sys_lab6_set_priority`）。`interrupt_handler()` 的时钟分支更新为：

```c
case IRQ_S_TIMER:
    clock_set_next_event();
    ticks++;
    if (current != NULL) {
        sched_class_proc_tick(current);
    }
    break;
```

设计理由：

- `clock_set_next_event()` 必须最先调用：SBI 定时器安排的是一次性时钟事件，不续期就不会有下一次时钟中断；
- `ticks++` 维持全局时钟计数，`sys_gettime` 以 `ticks * 10`（ms）向用户态提供时间；
- 用 `sched_class_proc_tick(current)` 取代 lab5 的 `current->need_resched = 1`：框架把节拍分发给当前调度类的 `proc_tick`——RR/Stride 各自递减 `time_slice`，减到 0 才置 `need_resched`；`current` 是 `idleproc` 时由 `sched_class_proc_tick` 直接置 `need_resched`。中断处理不直接改 `time_slice`，也不写死算法，保持"框架分发、策略决定节拍语义"的解耦；
- 不调用 `print_ticks()`：`DEBUG_GRADE` 下它会在第 `TICK_NUM`（100）个节拍 `panic("EOT: kernel seems ok.")`，约 1 s 就结束内核；而 `priority` 程序需要 `MAX_TIME = 2000ms`（约 200 个节拍），保留该调用会提前误杀测试（实测会缺 `all user-mode processes have quit.` 与 `init check memory pass.`）。`print_ticks()` 的函数定义保留，`IRQ_S_SOFT`、`IRQ_S_EXT`、default 分支与 lab3 的处理保持一致。

**验收：** `make grade` 的 RR 自测与 `priority` 程序（整树结果见第五节）。

**最终提示词：** 见 [`report/prompt.md`](./prompt.md) 第一节「提示词 0」；**实现迭代过程**见该节及 `prompt.md` 第四节第 1 条。

**任务三：理解题**（报告分析，6 小问）

**（1）`struct sched_class` 各函数指针的作用与调用时机，为什么用函数指针解耦**

| 函数指针 | 作用 | 调用时机 / 调用者 |
|---|---|---|
| `init(rq)` | 初始化运行队列（清空链表/斜堆、`proc_num = 0`、设定 `max_time_slice`） | 内核启动时 `sched_init()` 调用一次 |
| `enqueue(rq, proc)` | 把一个就绪进程放进运行队列（补时间片、入链表或斜堆、`proc_num++`） | `schedule()` 里当 `current` 仍可运行时入队；`wakeup_proc()` 唤醒新进程时入队 |
| `dequeue(rq, proc)` | 把进程从运行队列取出（出队/出堆、`proc_num--`） | `schedule()` 选中 `next` 之后调用（`pick_next` 本身不出队） |
| `pick_next(rq)` | 从运行队列中选出下一个要运行的进程（RR 取队首；Stride 取 stride 最小者并更新其 stride） | `schedule()` 里入队 `current` 之后调用 |
| `proc_tick(rq, proc)` | 每个时钟节拍消耗当前进程的时间片，减到 0 置 `need_resched` | 时钟中断 → `sched_class_proc_tick(current)` → 当前不是 `idleproc` 时调用 |

用**函数指针**而不是把调度函数写死，是因为"框架要做什么"（何时入队、何时选、何时切）与"算法怎么做"（按 FIFO 选还是按 stride 选）是两件独立的事。把算法暴露成一组函数指针，框架只依赖 `struct sched_class` 这个抽象接口，具体算法（RR、Stride、FIFO、CFS……）作为不同的 `sched_class` 实例存在；切换算法只需要改 `sched_init()` 里的一行赋值。这与 OS 原理里的"调度器与调度策略分离"一致，也是 C 语言里模拟面向对象（多态）的常见写法（Linux 的 `sched_class` 就是同一套思路）。

**（2）比较 lab5 与 lab6 的 `struct run_queue`，为什么同时需要链表与斜堆**

| | lab5 | lab6 |
|---|---|---|
| 有没有 `run_queue` | **没有**；所有进程都挂在全局 `proc_list` 上，`schedule()` 直接遍历它找 `PROC_RUNNABLE` | 有 `struct run_queue`：`run_list`（链表头）、`proc_num`（队列中进程数）、`max_time_slice`、`lab6_run_pool`（斜堆根指针） |
| 谁是"就绪队列" | `proc_list` 同时包含可运行、睡眠、僵尸等各种进程，靠扫描时判断 `state` 过滤 | `run_queue` 里只放可运行的进程，由调度类负责进出 |
| 队列结构 | 单一双向链表 | 链表 + 斜堆两种：RR 用 `run_list`，Stride 用 `lab6_run_pool` |
| 时间片 | 没有 `time_slice` 字段 | PCB 有 `time_slice`，`run_queue` 有 `max_time_slice` |

lab6 的运行队列需要同时容纳两种数据结构，是因为两种算法的"选下一个"需求不同：

- **RR** 需要"按入队顺序轮转"——用**双向链表**，入队加到队尾、`pick_next` 取队首，O(1)；
- **Stride** 需要"每次取 stride 最小者、并且维护有序性"——用**斜堆（skew heap）**这个优先队列，插入/删除/取堆顶都是 O(log n) 摊销，比每次扫描整条链表 O(n) 高效得多；`priority` 程序有多个优先级不同的进程，正是用它验证比例。

框架把两个字段放在同一个 `run_queue` 里，让不同的调度类各自使用自己需要的那个：RR 只用 `run_list`（`lab6_run_pool` 忽略），Stride 只用 `lab6_run_pool`（`run_list` 仅 `list_init` 一下）。`proc_num` 和 `max_time_slice` 是两者共用的状态。

**（3）`sched_init()` / `wakeup_proc()` / `schedule()` 在 lab6 中的变化及如何解耦**

| 函数 | lab5 | lab6 |
|---|---|---|
| `sched_init()` | 不存在（lab5 没有调度类） | 新增：初始化 `timer_list`，**把 `sched_class` 指向具体调度类**（本实验最终指向 `stride_sched_class`），设置 `rq->max_time_slice = MAX_TIME_SLICE`，调 `sched_class->init(rq)`，打印 `sched class: <name>` |
| `wakeup_proc()` | 只把 `state` 改为 `PROC_RUNNABLE`、`wait_state = 0` | 在 lab5 基础上，**当被唤醒的进程不是 `current` 时**调用 `sched_class_enqueue(proc)` 把它放进运行队列——"入队"这个动作委托给调度类 |
| `schedule()` | 自己遍历 `proc_list`：按"当前非 idle 从下一个、idle 从头"找 `PROC_RUNNABLE`，找不到选 `idleproc`，再 `proc_run` | 不再遍历链表：清 `need_resched` → 若 `current` 仍可运行则 `sched_class_enqueue(current)` → `sched_class_pick_next()` → 选中则 `sched_class_dequeue(next)` → 为空退回 `idleproc` → `proc_run(next)`。**选谁、怎么排全部交给调度类** |

解耦的关键是：lab6 的 `sched.c` 里再也没有任何算法判断（比如"当前是不是 idleproc""按什么顺序找"），只有对 `sched_class->xxx` 的通用调用；所有具体策略都在 `default_sched.c` / `default_sched_stride.c` 里。`wakeup_proc` 和 `schedule` 只负责"何时入队/出队/切换"，`sched_init` 负责"用哪个调度类"。

**（4）从内核启动到调度器初始化完成的流程，`default_sched_class` 如何与框架建立关联**

```
kern_entry（entry.S）：建立启动页表、设置 sp、跳 kern_init
kern_init（init.c）:
    memset(bss) → cons_init() → dtb_init()
    → pmm_init()          // 物理内存管理
    → pic_init(); idt_init()
    → vmm_init()          // 虚拟内存/地址空间
    → sched_init()        // ★ 调度器初始化
    → proc_init()         // 创建 idleproc / initproc（此时会用到 sched_class 的 enqueue）
    → clock_init(); intr_enable()
    → cpu_idle()          // 进入 idle 循环，need_resched 时调用 schedule()
```

`sched_init()` 的步骤：

1. `list_init(&timer_list)`；
2. `sched_class = &default_sched_class;`（lab6 默认是 RR；本实验最后改成 `&stride_sched_class`，即 Stride）；
3. `rq = &__rq; rq->max_time_slice = MAX_TIME_SLICE;`；
4. `sched_class->init(rq);`（调用具体调度类的 `init`，初始化 `run_list`/`lab6_run_pool`/`proc_num`）；
5. `cprintf("sched class: %s
", sched_class->name);`（启动日志里能看到 `sched class: stride_scheduler`）。

**关联方式**：`default_sched.h` 里有 `extern struct sched_class default_sched_class;`（以及 `stride_sched_class`），`sched.c` `#include <default_sched.h>` 后就能通过 `&default_sched_class` 取到它的地址——`sched_init()` 用这个地址给全局指针 `sched_class` 赋值，从此框架的所有调度操作都通过 `sched_class->xxx` 调用 RR 的实现。两个类在各自的 `.c` 文件中定义并初始化 `.name` 与五个函数指针，最后由链接器把它们连进来。

**（5）完整调度流程图与 `need_resched` 的作用**

```
                    ┌──────────────────────────────┐
                    │  时钟中断（每 10ms 一次）      │
                    └──────────────┬───────────────┘
                                   ▼
              trap → __alltraps → SAVE_ALL → trap_dispatch
                                   │
                    interrupt_handler(IRQ_S_TIMER)
                                   │
                 clock_set_next_event(); ticks++;
                                   │
                 sched_class_proc_tick(current)        ← 框架函数（sched.c）
                    ├─ current != idleproc → sched_class->proc_tick(rq, current)
                    │       └─ time_slice-- ; ==0 → current->need_resched = 1
                    └─ current == idleproc → current->need_resched = 1
                                   │
                 trap() 返回前检查（仅在从用户态/系统调用返回时）：
                    if (!in_kernel) {
                        if (current->need_resched) schedule();   ← 调度点
                    }
                                   ▼
              schedule()（关中断临界区）
                  current->need_resched = 0
                  if (current->state == PROC_RUNNABLE)
                        sched_class_enqueue(current)   → 调度类 enqueue：入链表/斜堆
                  next = sched_class_pick_next()        → 调度类 pick_next：RR 取队首 / Stride 取堆顶并更新 stride
                  if (next) sched_class_dequeue(next)   → 调度类 dequeue：出队
                  if (next == NULL) next = idleproc
                  next->runs++
                  if (next != current) proc_run(next)
                                   ▼
              proc_run(next)：current = next; 切 satp; switch_to(&prev->context, &next->context)
```

`need_resched` 的作用：它是**"该重新调度了"的标记**，把"发现该调度了"（时钟中断 / `do_yield` / `wakeup_proc` 等）与"真正执行调度"（`schedule()`）分开。中断处理里只置位、不立刻切换——因为中断上下文中直接切换会破坏当前执行流；等到陷阱返回的固定检查点（`trap()` 里 `if (current->need_resched) schedule();`）或 `cpu_idle()` 的循环里再真正调度。同时 `schedule()` 开头先把 `need_resched` 清 0，避免"刚调度完又被旧的标记立刻再调度一次"。

**（6）添加新调度算法（如 Stride）需要改哪些代码，框架为什么便于切换**

以从 RR 换成 Stride 为例，只需三步：

1. **新增一个调度类文件**（`default_sched_stride.c`）：实现 `init` / `enqueue` / `dequeue` / `pick_next` / `proc_tick` 五个接口，并定义一个 `struct sched_class stride_sched_class = {...}`，填好 `name` 和五个函数指针；
2. **在头文件声明它**（`default_sched.h` 中的 `extern struct sched_class stride_sched_class;`）——lab6 骨架已给出；
3. **在 `sched_init()` 中切换**：把 `sched_class = &default_sched_class;` 改成 `sched_class = &stride_sched_class;`。

除此之外，`sched.c` 的通用框架（`schedule`、`wakeup_proc`、`sched_class_proc_tick`）、`trap.c` 的时钟处理、`proc.c` 的进程管理都不需要改。这就是框架的价值：**调度策略被封装成一个 `sched_class` 实例，换算法就是换这个实例**；`proc.c` 的 PCB 预留了两种结构需要的字段（`run_link` 给链表、`lab6_run_pool` 给斜堆），也让新算法不用改数据结构。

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

**功能说明：**

在 `kern/schedule/default_sched.c` 中实现基于链表的 Round-Robin 调度器，五个接口与 `default_sched_class` 如下：

- `RR_init(rq)`：`list_init(&rq->run_list)` 初始化就绪链表的哨兵头，`rq->proc_num = 0`，并设置 `rq->max_time_slice = MAX_TIME_SLICE`（框架自测直接断言该字段）；
- `RR_enqueue(rq, proc)`：先 `assert(list_empty(&proc->run_link))` 防止同一 PCB 重复入队；若 `proc->time_slice <= 0` 或超过 `rq->max_time_slice`（新进程或上一轮已耗尽）则补满为 `rq->max_time_slice`；记录 `proc->rq = rq`，`list_add_before(&rq->run_list, &proc->run_link)` 插在哨兵头之前即**队尾**（FIFO），最后 `rq->proc_num++`；
- `RR_dequeue(rq, proc)`：`assert(!list_empty(&proc->run_link) && proc->rq == rq)` 校验状态一致，`list_del_init(&proc->run_link)` 摘下节点并恢复自环，`proc->rq = NULL`，`rq->proc_num--`；
- `RR_pick_next(rq)`：取 `list_next(&rq->run_list)`，若回到哨兵头说明队列为空返回 `NULL`，否则 `le2proc(le, run_link)` 返回队首 PCB；**只选不出队**，出队由 `schedule()` 在选中后调用 `sched_class_dequeue(next)`；
- `RR_proc_tick(rq, proc)`：`proc->time_slice > 0` 时减一，减到 0 置 `proc->need_resched = 1`，由 `trap()` 返回用户态前触发 `schedule()`；
- `default_sched_class`：`name = "RR_scheduler"`，把五个函数指针接入统一调度框架。

关键链表操作与边界情况：哨兵头 `rq->run_list` 让空队列和非空队列的判断统一为 `le == &rq->run_list`；`list_del_init` 留下的自环让 `assert(list_empty(&proc->run_link))` 能识别重复入队；`proc->rq`、`run_link`、`proc_num` 在每次 enqueue/dequeue 后保持同步；空队列时 `pick_next` 返回 `NULL`，由 `schedule()` 退回 `idleproc`。

**与 lab5 同名函数的对比：`schedule()`**（`kern/schedule/sched.c`）

`schedule()` 在 lab5 与 lab6 中都负责选择下一个进程并切换，但实现完全不同。lab5 的 `schedule()` 在关中断临界区内直接遍历全局 `proc_list`，找下一个 `PROC_RUNNABLE` 的线程（当前不是 `idleproc` 时从自己的下一个开始轮转），是写死在函数里的 FIFO/轮转；lab6 的 `schedule()` 只调用当前调度类的接口：清 `need_resched` → 当前若仍 `PROC_RUNNABLE` 则 `sched_class_enqueue(current)` → `next = sched_class_pick_next()` → `next != NULL` 则 `sched_class_dequeue(next)` → 为空退回 `idleproc` → `next != current` 则 `proc_run(next)`。

之所以必须做这一改动：如果保留 lab5 的 `schedule()`，它根本不会调用 `enqueue`/`dequeue`/`pick_next`，RR 与 Stride 的就绪队列形同虚设，`time_slice`、`lab6_stride`、`lab6_priority` 全部失效，调度退化为 FIFO；同理 `wakeup_proc()` 在 lab6 中也要在进程变为 `PROC_RUNNABLE` 且不是 `current` 时调用 `sched_class_enqueue(proc)`，否则被唤醒的进程进不了新就绪队列。`sched_init()` 则从固定使用 FIFO 变为“选定并初始化 `sched_class`”，最后把指针切到 `stride_sched_class`（由部分三完成）。

**调度现象与 RR 的优缺点：**

在 QEMU 中：`sched_init()` 打印 `sched class: RR_scheduler`，`[Test RR Scheduler] PASS`；运行 `priority` 时 5 个子进程按时间片轮流被选中，每个子进程的 `acc` 相近（不随优先级 1~5 变化），说明 RR 只保证均等机会而非按比例分配。RR 的优点是实现简单、公平、无饥饿，适合分时系统；缺点是忽略优先级（高优先级得不到更多 CPU）、时间片过小会引起频繁上下文切换和开销、时间片过大则交互响应变差（本实验默认 `MAX_TIME_SLICE = 5` 个节拍）。

**拓展思考：** 若要让 AI 生成支持优先级的 RR，提示词需要求按优先级组织多级队列或按权重计算时间片（例如 `time_slice` 按 `lab6_priority` 缩放、入队按优先级排序、`priority == 0` 按 1 兜底，并说明低优先级饥饿的缓解）；当前实现不支持多核：`sched.c` 只有全局单份 `__rq`/`current`/`idleproc`，没有 per-CPU 运行队列、CPU 亲和性、跨核唤醒与负载均衡，若要多核，提示词还需增加“每核独立 `run_queue`、per-CPU 变量、负载均衡、运行队列自旋锁”等要求。

**注意事项（指导书原文要点）：**

- 入队时若 `time_slice` 无效（<=0）要重置为 `rq->max_time_slice`，并维护 `proc->rq` 与 `rq->proc_num`。
- 出队要保持 `run_link`、`rq`、`proc_num` 三者一致；重复入队要能识别。
- `pick_next` 返回队首，空队列返回 `NULL`；**注意它不出队**（出队由 `schedule()` 负责）。
- `proc_tick` 递减时间片，减到 0 置 `need_resched`。
- 最后定义 `default_sched_class`（`name = "RR_scheduler"`），把五个函数接进去。

**验收标准：**

- `[Test RR Scheduler] PASS`
- `priority` 程序能在 RR 下运行（不要求优先级比例）

**最终提示词：**

见 `report/prompt.md` 第一节「提示词 1」，定稿原文如下：

````markdown
[PROMPT]
在 `kern/schedule/default_sched.c` 的 `//lab6 function2 2413628` 位置，按 lab6 调度器框架实现 Round-Robin（时间片轮转）调度模块：`RR_init`、`RR_enqueue`、`RR_dequeue`、`RR_pick_next`、`RR_proc_tick` 五个静态函数，并定义 `struct sched_class default_sched_class`（`name = "RR_scheduler"`）。`pick_next` 只选择队首、不出队，出队由框架 `schedule()` 负责。不要修改 `sched_init()` 和其它文件。

[RELY]
- `kern/schedule/sched.h`：`struct sched_class`（`name/init/enqueue/dequeue/pick_next/proc_tick`）、`struct run_queue`（`run_list/proc_num/max_time_slice/lab6_run_pool`）、`MAX_TIME_SLICE`（5）；
- `kern/process/proc.h`：`struct proc_struct` 的 `rq`、`run_link`、`time_slice`、`need_resched`，以及 `le2proc(le, run_link)`；
- `libs/list.h`：`list_init`、`list_add_before`、`list_del_init`、`list_next`、`list_empty`；`kern/debug/assert.h` 的 `assert`；`default_sched.h` 的 `extern struct sched_class default_sched_class`。

[GUARANTEE]
五个静态函数 + `struct sched_class default_sched_class` 的定义（与 `default_sched.h` 的 `extern` 声明一致），全部写在 `default_sched.c` 内；不新增全局状态，不改其它文件。

[SPECIFICATION]
1. `RR_init(rq)`：`list_init(&rq->run_list);`、`rq->proc_num = 0;`、`rq->max_time_slice = MAX_TIME_SLICE;`（框架自测直接断言 `max_time_slice`，必须在这里设置）；
2. `RR_enqueue(rq, proc)`：`assert(list_empty(&proc->run_link));` 防止重复入队；若 `proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice` 则重置为 `rq->max_time_slice`；`proc->rq = rq;`；`list_add_before(&rq->run_list, &proc->run_link);` 插到队尾（FIFO）；`rq->proc_num++;`；
3. `RR_dequeue(rq, proc)`：`assert(!list_empty(&proc->run_link) && proc->rq == rq);`；`list_del_init(&proc->run_link);`；`proc->rq = NULL;`；`rq->proc_num--;`；
4. `RR_pick_next(rq)`：`list_entry_t *le = list_next(&rq->run_list);` 若 `le == &rq->run_list` 返回 `NULL`；否则返回 `le2proc(le, run_link)`；只查看队首，不出队、不改时间片；
5. `RR_proc_tick(rq, proc)`：`proc->time_slice > 0` 时减一；若 `proc->time_slice == 0` 置 `proc->need_resched = 1`；
6. `default_sched_class`：`.name = "RR_scheduler"`，五个函数指针分别指向上述函数；
7. Pre-Condition：`rq` 由 `sched_init()` 或框架自测初始化；Post-Condition：任何时刻 `run_link`、`proc->rq`、`proc_num` 三者一致；空队列时 `pick_next` 返回 `NULL`。
````

**实现迭代过程：**

1. **初版**：按指导书的"基本思路"把五项接口规格写成提示词，AI 生成的 `default_sched.c` 首次编译即通过 `[Test RR Scheduler]` 自测（`name == "RR_scheduler"`、`proc_num`、`max_time_slice`、入队补时间片、`pick_next` 不出队、`proc_tick` 置 `need_resched`、`dequeue` 后 `proc_num == 0` 均满足）。
2. **对照自测逐条检查边界**：`tools/test_lab6.c` 用清零的 mock `run_queue` 调 `init`，若忘记设置 `max_time_slice` 第一段就失败；mock 进程只 `memset` + `list_init(&run_link)`，因此 `enqueue` 的 `assert(list_empty(&run_link))` 必须依赖自环节点；`pick_next` 若在内部顺手出队，`schedule()` 随后还会 `dequeue` 一次导致重复删除。将这些约定写死在提示词 `[SPECIFICATION]` 中，定稿实现未再出现这些错误。
3. **集成验证**：在本地用 lab5 的 `pmm.c` / `vmm.c` / `switch.S` 与一个临时 `schedule()` 补齐部分三的代码（仅用于验证部分一，未提交）后运行 `make grade`：`[Test RR Scheduler] PASS`、`[Test Stride Scheduler] PASS`，`priority` 在 RR 下能跑完并输出全部检查项，总分 60/60。整树最终结果与截图见第五节。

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

**功能说明：**

在 `kern/schedule/default_sched_stride.c` 中实现基于斜堆的 Stride 调度器。每个进程有两个调度相关量：`lab6_stride`（已累积的步数）与 `lab6_priority`（优先级，越大分到的 CPU 时间越多）。每被调度一次，进程的 `lab6_stride += pass`，其中 `pass = BIG_STRIDE / priority`（`priority==0` 时按 1 处理，`BIG_STRIDE = 0x7FFFFFFF`）。`pick_next` 每次取斜堆顶（stride 最小的进程）并立即更新它的 stride，因此优先级高（pass 小）的进程更频繁地被选中，长期获得的 CPU 时间与优先级成正比。

六个函数：

- `proc_stride_comp_f`：把两个 `skew_heap_entry_t*` 用 `le2proc()` 还原成 PCB，按 `(int32_t)(p->lab6_stride - q->lab6_stride)` 的符号返回 -1/0/1（`BIG_STRIDE` 保证任意两 stride 之差不超过 2^31-1，带符号差值可正确处理无符号回绕）。
- `stride_init`：`list_init(&rq->run_list)`、`rq->lab6_run_pool = NULL`、`rq->proc_num = 0`、`rq->max_time_slice = MAX_TIME_SLICE`。
- `stride_enqueue`：时间片 <=0 时补成 `rq->max_time_slice`；`proc->rq = rq`；`skew_heap_insert` 入堆；`rq->proc_num++`。
- `stride_dequeue`：`skew_heap_remove` 出堆；`proc->rq = NULL`；`rq->proc_num--`。
- `stride_pick_next`：堆空返回 `NULL`，否则取堆顶进程、更新其 stride 并返回（**不出队**，出队由 `schedule()` 负责）。
- `stride_proc_tick`：`time_slice > 0` 时递减，减到 0 置 `need_resched = 1`。

最后定义 `struct sched_class stride_sched_class`（`name = "stride_scheduler"`）把六个函数接进框架；`sched_init()` 中的切换由部分三负责。

**注意事项（指导书原文要点）：**

- `pass = BIG_STRIDE / priority`（优先级为 0 时按 1 处理），`stride += pass`。
- 每次 `pick_next` 选 stride 最小者并**立刻更新其 stride**。
- 比较函数必须处理 **32 位无符号溢出**：用带符号差值比较，`BIG_STRIDE = 0x7FFFFFFF`。
- 用 `skew_heap_insert/remove/init` 维护 `rq->lab6_run_pool`，同步 `proc_num`。
- 最后定义 `stride_sched_class`（`name = "stride_scheduler"`）；并在 `sched_init()` 中把 `sched_class` 切成它。

**验收标准：**

- `[Test Stride Scheduler] PASS`
- `priority` 程序的输出中，各子进程的 `acc` 大致与优先级成正比

**最终提示词：**

见 `report/prompt.md` 第二节「提示词 1」，定稿原文如下：

````markdown
[PROMPT]
在 `kern/schedule/default_sched_stride.c` 中 `//lab6 function3 2410868` 的位置，按 lab6 的调度器框架实现 Stride 调度模块：斜堆比较函数 `proc_stride_comp_f`、`stride_init`、`stride_enqueue`、`stride_dequeue`、`stride_pick_next`、`stride_proc_tick` 六个函数，并定义 `struct sched_class stride_sched_class`（`name = "stride_scheduler"`）。`pick_next` 只选择并更新 stride，不出队；出队由框架 `schedule()` 负责。不要修改 `sched_init()`（切换由部分三做）。

[RELY]
- `kern/schedule/sched.h`：`struct sched_class`（`name/init/enqueue/dequeue/pick_next/proc_tick`）、`struct run_queue`（`run_list/proc_num/max_time_slice/lab6_run_pool`）、`MAX_TIME_SLICE`；
- `kern/process/proc.h`：`struct proc_struct` 的 `lab6_run_pool`、`lab6_stride`、`lab6_priority`、`time_slice`、`need_resched`、`rq`，`le2proc(le, member)`；
- `libs/skew_heap.h`：`skew_heap_entry_t`、`skew_heap_init/insert/remove(a, b, comp)`，比较函数原型 `int (*)(void *, void *)`，返回 -1 表示 a 优先；
- `libs/list.h` 的 `list_init`；lab4 的 FIFO/RR 调度器写法。

[GUARANTEE]
六个函数 + `struct sched_class stride_sched_class` 的定义（与 `default_sched.h` 的 `extern` 声明一致）。

[SPECIFICATION]
1. `proc_stride_comp_f(a,b)`：把 a、b 当 `&proc->lab6_run_pool` 用 `le2proc` 还原成 PCB；用 `int32_t c = (int32_t)(p->lab6_stride - q->lab6_stride)` 判断，c>0 返回 1，c==0 返回 0，否则返回 -1（处理 32 位无符号回绕）；
2. `stride_init(rq)`：`list_init(&rq->run_list)`、`rq->lab6_run_pool=NULL`、`rq->proc_num=0`、`rq->max_time_slice=MAX_TIME_SLICE`；
3. `stride_enqueue(rq, proc)`：若 `proc->time_slice<=0` 则置为 `rq->max_time_slice`；设 `proc->rq=rq`；`rq->lab6_run_pool=skew_heap_insert(rq->lab6_run_pool, &proc->lab6_run_pool, proc_stride_comp_f)`；`rq->proc_num++`；不要对 `proc->run_link` 做断言或 `list_init`，它由 `skew_heap_insert` 内的 `skew_heap_init` 重置；
4. `stride_dequeue(rq, proc)`：`rq->lab6_run_pool=skew_heap_remove(...)`；`proc->rq=NULL`；`rq->proc_num--`；
5. `stride_pick_next(rq)`：堆空返回 NULL；否则 `le2proc(rq->lab6_run_pool, lab6_run_pool)` 取堆顶，令 `priority = lab6_priority ? lab6_priority : 1`，`lab6_stride += BIG_STRIDE / priority`，返回该进程；
6. `stride_proc_tick(rq, proc)`：`time_slice>0` 时减一，减到 0 时置 `need_resched=1`；
7. `#define BIG_STRIDE 0x7FFFFFFF`；`stride_sched_class` 填好 name 与六个函数指针；不改 `sched_init()`。
````

**实现迭代过程：**

1. **第一轮**：按指导书的"基本思路"让 AI 生成六个函数。`proc_stride_comp_f` 直接按无符号比较 stride，`pick_next` 直接把 `lab6_priority` 当除数。
2. **第二轮**：指出 stride 会回绕后，把比较改成 `(int32_t)(p->lab6_stride - q->lab6_stride)` 的符号判断（依据：任意两进程 stride 差不超过 `BIG_STRIDE = 0x7FFFFFFF`）；并在 `pick_next` 计算 pass 前把 0 优先级按 1 处理。
3. **第三轮**：对照 `tools/test_lab6.c` 的自测断言检查边界：自测的 mock 进程只 `memset` + `skew_heap_init`，没有 `list_init(&run_link)`，因此删掉了 `enqueue` 里的 `assert(list_empty(&run_link))`；同时确认 `pick_next` 只选不出队、`dequeue` 自己维护 `proc_num`、堆空返回 `NULL`、`stride_init` 设置 `max_time_slice`。
4. **集成**：整树构建与 `make grade` 由组长在部分一、部分三代码就位后进行，结果见第五节。

**补充分析（指导书「功能模块三」要求，部分三汇总）**

**提示词如何描述 Stride 调度规则、运行队列数据结构、stride 溢出处理与调度框架接口**

- **调度规则**：在 `[PROMPT]` 与 `[SPECIFICATION]` 中写明了 `pass = BIG_STRIDE / priority`（`priority == 0` 时按 1 处理）、`stride += pass`、每次 `pick_next` 取 stride 最小者并**立即更新其 stride**、`pick_next` 只选不出队这几条规则；
- **运行队列数据结构**：在 `[RELY]` 中给出了 `run_queue` 的 `lab6_run_pool`（斜堆根）、`proc_num`、`max_time_slice`，以及 `proc_struct` 的 `lab6_run_pool`、`lab6_stride`、`lab6_priority`，并指定用 `skew_heap_insert/remove` 维护斜堆；
- **stride 溢出处理**：明确要求用 `(int32_t)(a - b)` 的符号比较（而不是直接比 `uint32_t`），并给出依据：任意两进程 stride 之差不超过 `BIG_STRIDE = 0x7FFFFFFF`；
- **调度框架接口**：在 `[GUARANTEE]` 中列出了六个函数与 `stride_sched_class` 的 name 及五个函数指针，并写明 `enqueue` 补时间片、`dequeue` 维护 `proc_num`、`proc_tick` 时间片归零置 `need_resched`、`pick_next` 不出队。

**AI 生成结果是否满足要求**：初版不满足（无符号直接比较 stride、`priority == 0` 会除零、`pick_next` 内顺手出队、`enqueue` 里对 `run_link` 做断言而自测 mock 未初始化 `run_link`）；经三轮迭代修改提示词后满足——`[Test Stride Scheduler] PASS`，`priority` 程序中各子进程 `acc` 随优先级单调递增（见第五节），溢出比较与边界处理均符合 `[SPECIFICATION]`。

**为什么 Stride 调度中长期分配到的时间片与优先级成正比**

设进程 `i` 的步长为 `pass_i = BIG_STRIDE / priority_i`。每次 `pick_next` 选中 stride 最小的进程并让它前进 `pass_i`，因此：

1. 被选中的进程执行一次后 stride 增加 `pass_i`，它"让出"了领先位置，其他 stride 更小的进程将被优先选中；最终所有就绪进程的 stride 都会围绕同一个水平线波动，任意时刻最大与最小 stride 之差不超过最大步长 `PASS_MAX`（`≤ BIG_STRIDE`）；这也是能用带符号差值比较的基础。
2. 经过足够多的时间片（一个"大循环"）后，每个进程的 stride 都从同一水平线增长到下一个水平线；进程 `i` 每被选中一次增加 `pass_i`，所以它在一个大循环内被选中的次数 `n_i` 满足 `n_i · pass_i ≈ 常数`（各进程的总推进量相同）。
3. 于是 `n_i ∝ 1/pass_i = priority_i / BIG_STRIDE ∝ priority_i`——优先级越高，步长越小，被选中的次数越多，长期获得的 CPU 时间与优先级成正比。

实验中的 `priority` 输出（`acc` 随优先级递增）正是这一结论的验证；由于 `BIG_STRIDE / priority` 是整数除法，实际比例是近似的。

---

### 扩展练习（Challenge，选做）

本次未实现 Challenge（两个 Challenge 均未做），这里说明思路：

**Challenge 1（FIFO、SJF 等其他调度算法）**：在 lab6 的框架下，新增一种算法只需写一个新的 `struct sched_class` 实例。例如 FIFO 可以用链表实现"先来先服务"（`enqueue` 加队尾、`pick_next` 取队首、`proc_tick` 不做时间片抢占，进程一直运行到主动让出）；SJF 则需要记录每个进程的估计运行时间，`pick_next` 选最短任务。定量比较可用 `priority` 或自写用户程序统计各进程的 `acc`（累计执行次数）、完成时间、等待时间，比较吞吐量、响应时间与公平性。

**Challenge 2（Linux CFS，不计成绩）**：CFS 的思路是给每个进程维护 `vruntime`（虚拟运行时间），每次选 vruntime 最小的进程，`enqueue`/`pick_next` 时按权重更新；可以用红黑树（或本实验的 `skew_heap`）做按 vruntime 排序的优先队列，并在 `proc_tick` 中根据时间片更新 vruntime 与 `need_resched`。框架同样不需要改动，只需替换调度类。

---

## 五、测试与验证

**编译与运行（`make qemu`）：**

`make` 编译通过（唯一一条警告是 `user/testbss.c` 里故意越界访问的测试代码）。默认运行 `exit` 程序，启动过程按顺序可以观察到：

1. **内核自检**：`memory management: default_pmm_manager` → `check_alloc_page()` / `check_pgdir()` / `check_boot_pgdir()` → `use SLOB allocator` → `check_vma_struct()` / `check_vmm()` → `sched class: stride_scheduler` → `++ setup timer interrupts`。
2. **调度器已切换为 Stride**：`sched class: stride_scheduler` 说明 `sched_init()` 里 `sched_class` 指向的是 `stride_sched_class`（如果仍是 `default_sched_class` 会打印 `RR_scheduler`）。
3. **用户程序运行**：`kernel_execve: pid = 2, name = "exit".` → fork/wait 输出 → `exit pass.` → `all user-mode processes have quit.` → `init check memory pass.`。末尾的 `kernel panic ... initproc exit.` 是预期行为（`init_main` 返回后 `do_exit` 不允许 `initproc` 退出）。

```
check_pgdir() succeeded!
check_boot_pgdir() succeeded!
use SLOB allocator
kmalloc_init() succeeded!
check_vma_struct() succeeded!
check_vmm() succeeded.
sched class: stride_scheduler
++ setup timer interrupts
kernel_execve: pid = 2, name = "exit".
I am the parent. Forking the child...
I am parent, fork a child pid 3
I am the parent, waiting now..
I am the child.
waitpid 3 ok.
exit pass.
all user-mode processes have quit.
init check memory pass.
kernel panic at kern/process/proc.c:568:
    initproc exit.
```

![make qemu 运行结果](./images/lab6_qemu.png)

**自动评分（`make grade`）：**

`make grade` 注入两个调度器自测并运行 `priority` 程序，实测输出：

```
  -check result:                    [Test RR Scheduler] PASS / [Test Stride Scheduler] PASS
  -check output:                    OK
Total Score: 60/60
```

得分构成（`tools/grade.sh` 的 `default_check`）：RR 调度器自测 10 分（`[Test RR Scheduler] PASS`）+ Stride 调度器自测 10 分（`[Test Stride Scheduler] PASS`）+ `priority` 程序输出 30 分 + 内核自检 10 分。

**`priority` 程序在 Stride 下的典型输出**（`make build-priority && make qemu`）：

```
sched class: stride_scheduler
kernel_execve: pid = 2, name = "priority".
set priority to 6
main: fork ok,now need to wait pids.
set priority to 5
set priority to 4
set priority to 3
set priority to 2
set priority to 1
child pid 3, acc 412000, time 2010
main: pid 3, acc 412000, time 2010
child pid 7, acc 1356000, time 2020
child pid 6, acc 1136000, time 2030
child pid 5, acc 936000, time 2040
child pid 4, acc 696000, time 2040
main: pid 4, acc 696000, time 2050
main: pid 5, acc 936000, time 2050
main: pid 6, acc 1136000, time 2050
main: pid 7, acc 1356000, time 2060
main: wait pids over
sched result: 1 2 2 3 3
all user-mode processes have quit.
init check memory pass.
```

可以看到五个子进程的累计执行次数 `acc` 随优先级单调增加（`412000 → 696000 → 936000 → 1136000 → 1356000`，优先级 1～5），与 Stride "CPU 时间与优先级成正比"的预期一致；`sched result` 一行也说明调度器按优先级排序选中了各子进程。

![make grade 评分结果](./images/lab6_grade.png)

---

## 六、实验总结与收获

### 对操作系统的理解

**1. 本实验中重要的知识点，及与 OS 原理中对应知识点的关系**

| 本实验中的知识点 | 对应 OS 原理中的知识点 | 含义、关系与差异 |
|---|---|---|
| `struct sched_class` 函数指针表 | 调度器与调度策略分离 | 原理讲"调度算法有多个、调度器框架通用"；本实验用函数指针表把 RR/Stride 封装成 `sched_class` 实例，`schedule()` 只调接口。**关系**：完全对应，相当于策略模式在 C 中的实现。 |
| `run_queue` + `proc_list` | 就绪队列 | 原理中就绪队列只放可运行进程；本实验 `run_queue` 里也只放 RUNNABLE 进程，`proc_list` 仍保留全部进程用于父子关系与遍历。**差异**：单核只有一个全局 `rq`。 |
| `time_slice` / `proc_tick` / `need_resched` | 时间片、时钟中断、抢占 | 原理讲时间片轮转让出 CPU；本实验时钟中断调用 `sched_class_proc_tick` 扣减时间片，归零置 `need_resched`，在 trap 返回路径上 `schedule()`。**差异**：内核线程不可抢占，`need_resched` 只在返回用户态时统一检查。 |
| RR 调度算法 | 时间片轮转 | 一致：入队尾、取队首、时间片耗尽回队尾，每人机会均等。**差异**：没有优先级，各进程分到的时间相等。 |
| Stride 调度（`pass = BIG_STRIDE / priority`、`stride += pass`） | 基于优先级的公平调度 | 原理讲"按权重分配 CPU"；本实验用 stride 累积与最小 stride 优先，长期时间与优先级成正比。**关系**：对应"比例共享/权重公平"类调度。 |
| 优先级 `lab6_priority` 与 `lab6_set_priority` | 进程优先级 | 原理中优先级由调度器设定；本实验由用户进程通过系统调用 `SYS_lab6_set_priority` 设置，越大优先级越高（pass 越小）。 |
| 斜堆 `skew_heap` 实现优先队列 | 优先队列 / 堆 | 原理讲堆/优先队列的 O(log n) 操作；本实验用 skew heap 维护 stride 最小的进程，避免 O(n) 扫描。 |
| 无符号溢出下的 stride 比较 | 整数溢出 / 比较器设计 | 原理一般不考虑回绕；本实验 `uint32_t stride` 会回绕，用 `(int32_t)(a - b)` 的符号比较——因为任意两 stride 之差不超过 `BIG_STRIDE = 0x7FFFFFFF`。 |
| `wakeup_proc` 入队、`schedule` 出队 | 进程状态转换（就绪/运行） | 原理讲就绪 ↔ 运行转换；本实验 `wakeup_proc` 把 RUNNABLE 进程 `enqueue`，`schedule` `pick_next` 后 `dequeue`，`proc_run → switch_to` 完成切换。 |

**2. OS 原理中很重要、但本实验没有对应上的知识点**

1. **多核（SMP）调度**：本实验只有单 Hart、一个全局 `rq` 和一个 `current`，没有每核就绪队列、负载均衡、核间中断（IPI）与 TLB shootdown。框架里虽然留了 `load_balance`/`get_proc` 的注释，但未实现。
2. **优先级继承与实时调度**：只有 Stride 的静态优先级，没有 SCHED_FIFO/SCHED_RR 实时调度、优先级反转、优先级继承；优先级也只在 Stride 下生效（RR 完全忽略 `lab6_priority`）。
3. **多级反馈队列与动态优先级**：没有根据进程行为动态调整优先级（如 MLFQ），优先级只在用户显式调用 `lab6_set_priority` 时改变。
4. **睡眠/阻塞的完整机制**：只有 `do_wait`/`do_sleep` 式的 `PROC_SLEEPING` 与 `wakeup_proc`，没有信号量/互斥锁驱动的等待队列，也没有计时睡眠的定时器。
5. **调度器的能耗/延迟权衡**：没有考虑 CPU 负载均衡、cache 亲和性、唤醒抢占等现代调度器特性。
6. **CFS 等高级公平调度算法**：未实现 vruntime、红黑树、权重与 nice 值映射。
7. **内核线程的抢占**：本实验内核线程不可抢占，`need_resched` 只在 trap 返回（用户态）时检查；没有内核抢占点（如 cond_resched）。
8. **调度统计与调试接口**：没有 `/proc` 一类的调度统计、运行队列长度监控。

### AI 协作开发的经验

**1. 提示词要写清"框架接口"的语义，而不是只写算法名字。**

实现 RR 时，只告诉 AI"实现时间片轮转调度"远远不够：`pick_next` 要不要出队？`init` 要不要设 `max_time_slice`？`enqueue` 对 `time_slice <= 0` 怎么处理？这些是框架与调度类之间的契约，测试也正是按这些断言检查的。把 `struct sched_class` 五个接口的 Pre/Post-Condition 和测试断言写进 `[SPECIFICATION]`，生成结果一次就对齐了。

**2. 把 `sched_init()` 的切换写进提示词，否则系统仍跑 RR。**

Stride 模块写完后，`priority` 程序的输出里却是 `RR_scheduler`——因为 `sched_init()` 里还指向 `default_sched_class`。提示词里必须明确"完成后要把 `sched_init()` 里的 `sched_class` 切换成 `stride_sched_class`"，并说明这是部分三的职责而非 Stride 模块本身。

**3. 无符号溢出问题必须在提示词里点破。**

`lab6_stride` 是 `uint32_t`，回绕后直接比较大小会选错进程。第一版生成结果就是直接比较；在 `[SPECIFICATION]` 里写明 `BIG_STRIDE = 0x7FFFFFFF` 和"用 `(int32_t)(a - b)` 的符号比较"之后才正确。这类"数学上成立、计算机上不成立"的细节，AI 不会主动想到，得由提示词给出。

**4. 骨架的 `proc.c` 是整文件空壳，这是本次最大的"坑"。**

lab6 的 `proc.c` 只保留了辅助函数；如果直接 `make`，几十个未定义符号会让人以为是自己写错了。提示词里应当先问清楚"哪些代码是框架提供的、哪些需要从 lab5 搬回"，把"整文件补回"作为独立的一步，再在它之上做 lab6 的 `alloc_proc` 更新。

**5. 解析依赖要抓住 `default_sched.h` 这个接口。**

`sched.c`、`default_sched.c`、`default_sched_stride.c` 三方通过 `default_sched.h` 里两个 `extern` 声明连接：`default_sched_class` 和 `stride_sched_class`。只要这两个符号存在且 `sched_class` 指向其一，框架就能工作。理解这一点后，"新增一种调度算法要改哪些地方"就一目了然：新增一个 `.c` + 在 `sched_init()` 里切换。

---

## 七、提交前自检

- [x] 十一处 lab2~lab5 代码已补回，全部 `lab6 functionN YOUR CODE` 已填并替换为学号
- [x] `proc.c` 已恢复完整进程管理代码，且 `alloc_proc()` 初始化了全部调度字段
- [x] `sched_init()` 已切换到 `stride_sched_class`
- [x] `make` 编译通过（唯一一条警告是 `user/testbss.c` 故意越界访问的测试代码）
- [x] `make grade` 通过（RR / Stride 两个测试都 PASS）
- [x] 功能模块一的三道理解题已作答
- [x] 全文无"待填写"；每个功能模块都有「最终提示词」与「实现迭代过程」
- [x] `prompt.md` 三节齐全，迭代记录表已填
- [x] `images/` 下截图齐全且为真实截图，路径为相对路径
- [x] 成果在 `lab6` 分支，根目录只有 `code/` 与 `report/`
