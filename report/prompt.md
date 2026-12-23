# Lab 6 提示词汇总

> **本文件的组织方式**
>
> 本文件按小组成员分部分汇总本实验使用过的提示词：
>
> - **部分一：时钟节拍更新 + Round-Robin** —— 负责人 2413628-黄乐仁
> - **部分二：PCB 调度字段 + Stride** —— 负责人 2410868-孙锘梵
> - **部分三：schedule() 重构与前序补回** —— 负责人 2412796-杨斯源（组长）
>
> 统一采用 lab0.5 规定的四段式框架：
>
> ```
> [PROMPT]        做什么、改哪里、怎么改
> [RELY]          可以依赖什么——宏定义、数据结构、已有函数
> [GUARANTEE]     必须实现或修改什么——需要交付的函数列表
> [SPECIFICATION] 每个函数的详细行为规格（Pre-Condition / Post-Condition / Case / Requirements）
> ```
>
> **lab6 的特点**：本实验依赖 lab2~lab5，代码里有**十一处**空缺需要补回；`kern/process/proc.c` 是**整文件空壳**，需要先把 lab5 的进程管理代码整体搬回，再做 lab6 的 `alloc_proc()` 更新。调度框架的五个接口都在 `struct sched_class` 里，提示词必须把接口语义写清楚。

---

## 一、部分一：时钟节拍更新与 Round-Robin

### 提示词 0：更新 `interrupt_handler()` 的时钟节拍

> 在 lab5 的 `interrupt_handler()` 基础上，把时钟中断的节拍交给 `sched_class_proc_tick(current)`。

````markdown
[PROMPT]
在 `kern/trap/trap.c` 的 `//lab6 function1-2 2413628 update interrupt_handler` 位置，对照 lab5 补回 `interrupt_handler()` 和 `exception_handler()`（以及 `trapentry.S`、`syscall.c` 中标有 lab3/lab5 的空缺），并完成 Lab 6 的更新：`IRQ_S_TIMER` 分支在调用 `clock_set_next_event()` 续期、`ticks++` 计数之后，若 `current != NULL` 则调用 `sched_class_proc_tick(current)` 把时钟节拍交给当前调度类。保留其它中断分支与 `trap()`/`trap_dispatch()` 不变；不要在中断处理里直接递减 `time_slice`、直接写 `current->need_resched = 1` 或写死某一种调度算法；节拍分支不要再调用 `print_ticks()`。

[RELY]
- `kern/schedule/sched.h`：`sched_class_proc_tick(struct proc_struct *proc)` —— 非 `idleproc` 时转调 `sched_class->proc_tick(rq, proc)`，对 `idleproc` 直接置 `need_resched = 1`；
- `kern/trap/trap.c` 已有：`clock_set_next_event()`、`ticks`（`kern/driver/clock.h`）、`current`（`kern/process/proc.h`）、`print_trapframe()`、`print_ticks()`、`trap_in_kernel()`；
- `libs/riscv.h`：`IRQ_S_TIMER = 5`、`IRQ_S_SOFT`、`IRQ_S_EXT`、`CAUSE_ILLEGAL_INSTRUCTION`、`CAUSE_BREAKPOINT`、`CAUSE_USER_ECALL`；
- lab5 分支 `code/kern/trap/trap.c` 的 `interrupt_handler()` / `exception_handler()` 实现；`kern/trap/trapentry.S`、`kern/syscall/syscall.c` 同理对照 lab5 补回。

[GUARANTEE]
只更新 `interrupt_handler()` 的 `IRQ_S_TIMER` 分支；`exception_handler()`、`trapentry.S` 的 `RESTORE_ALL`/`__alltraps`、`syscall.c` 的九个 `sys_*` 与 `syscall()` 按 lab5 原样补回（保留 lab6 已提供的 `sys_gettime` / `sys_lab6_set_priority`）。不修改 `trap()`、`trap_dispatch()`，不新增全局状态。

[SPECIFICATION]
1. Pre-Condition：中断类 trap 由 `trap_dispatch()` 转发到 `interrupt_handler(tf)`，`tf->cause` 最高位为 1；
2. 入口剥离中断标志：`uintptr_t cause = tf->cause & ~(1UL << 63);`；
3. `case IRQ_S_TIMER`：
   - 先调用 `clock_set_next_event()` 重新设置下一次时钟事件（SBI 定时器是一次性的，不续期就不会再收到中断）；
   - `ticks++`；
   - `if (current != NULL) { sched_class_proc_tick(current); }`，由调度类决定扣减时间片与置 `need_resched`；
   - 不在此分支调用 `print_ticks()`：`DEBUG_GRADE` 下它会在第 `TICK_NUM`（100）个节拍 panic，约 1 秒后结束内核，而 `priority` 程序需要 `MAX_TIME = 2000ms`（约 200 个节拍）；
4. `case IRQ_S_SOFT` / `case IRQ_S_EXT`：保持 lab3 的 `cprintf` 提示；
5. `default`：打印 `Unknown interrupt: cause ...` 与 `print_trapframe(tf)`，不 `panic()`；
6. Post-Condition：下一次时钟事件已安排、`ticks` 已递增、当前进程时间片由调度类更新；时间片到 0 时 `proc_tick` 置 `need_resched = 1`，中断返回用户态前由 `trap()` 调用 `schedule()`；
7. 保留 `//lab6 function1-2 2413628 update interrupt_handler` 注释（`YOUR CODE` 已替换为学号）。
````

### 提示词 1：实现 Round-Robin 调度模块

> 在 `kern/schedule/default_sched.c` 的 `//lab6 function2 YOUR CODE` 处生成五个接口与 `default_sched_class`。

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

**生成的代码出了什么问题、怎么解决的：**

> 提示词 0：
> - 第一版让 AI 照着 lab5 的 `interrupt_handler()` 搬回、只把 `current->need_resched = 1` 换成 `sched_class_proc_tick(current)`，保留了 `if (ticks % TICK_NUM == 0) print_ticks();`。编译与 RR/Stride 自测都能通过，但 `make grade` 的 `priority` 阶段失败：内核在输出 `100 ticks` 后触发 `panic("EOT: kernel seems ok.")`，缺少 `all user-mode processes have quit.` 与 `init check memory pass.`。原因是 `DEBUG_GRADE` 下 `print_ticks()` 会在第 100 个节拍（10ms × 100 = 1s）主动 panic 结束内核，而 `priority` 的 `MAX_TIME = 2000ms`（约 200 个节拍），永远等不到子进程结束。
> - 解决：在提示词里明确 lab6 的时钟分支只做"续期 → `ticks++` → `sched_class_proc_tick(current)`"，不调用 `print_ticks()`（函数定义保留、不改 lab3 其它分支）；同时强调不要在中断里直接改 `time_slice` / `need_resched`，交给调度类处理。修改后 `make grade` 的 priority 段通过（总分 60/60）。
>
> 提示词 1：
> - 初版提示词生成的 RR 模块一次通过 `[Test RR Scheduler]` 自测；对照 `tools/test_lab6.c` 的断言逐条检查时，重点把几处容易出错的约定写死在提示词的 `[SPECIFICATION]` 里：`RR_init` 必须设 `max_time_slice = MAX_TIME_SLICE`（自测第一段就断言）、`pick_next` 只选不出队（否则 `schedule()` 会重复出队）、`enqueue` 用 `list_add_before(&rq->run_list, ...)` 插到队尾（用 `list_add` 会变成 LIFO、失去轮转）、`dequeue` 用 `list_del_init` 并清空 `proc->rq` 且 `proc_num--`、`enqueue` 对 `time_slice <= 0` 补满时间片并用 `assert(list_empty(&run_link))` 拒绝重复入队。
> - 在完整流程中（`schedule()` 负责 enqueue 当前 → `pick_next` → `dequeue` 下一个 → `proc_run`）验证了：时间片耗尽时 `need_resched` 被置位，`trap()` 返回用户态前切走，进程重新入队到队尾。

---

## 二、部分二：PCB 调度字段与 Stride

### 提示词 0：更新 `alloc_proc()` 的调度字段

> 在 `kern/process/proc.c` 的 `//lab6 function1-1` 处，为 `rq` / `run_link` / `time_slice` / `lab6_run_pool` / `lab6_stride` / `lab6_priority` 设置初值。

````markdown
[PROMPT]
在 `kern/process/proc.c` 中 `//lab6 function1-1 2410868` 的位置更新 `alloc_proc()`：在原有 lab2~lab5 字段初始化之后，为 lab6 新增的 6 个调度字段设置初值。旧的字段初始化保持不变，也不要在这里把进程加入运行队列。

[RELY]
- `kern/process/proc.h` 的 `struct proc_struct`（全部字段与类型）；
- 已实现的 `kmalloc()`、`memset()`；`libs/list.h` 的 `list_init()`；`libs/skew_heap.h` 的 `skew_heap_init()`；
- lab4/lab5 的字段语义：`state=PROC_UNINIT`、`pid=-1`、`kstack`、`tf`、`pgdir=boot_pgdir_pa`、`mm`、`cptr/yptr/optr`、`wait_state`、`exit_code` 等。

[GUARANTEE]
只修改 `alloc_proc()`（`static struct proc_struct *alloc_proc(void)`），不新增其他全局状态。

[SPECIFICATION]
1. 用 `kmalloc(sizeof(struct proc_struct))` 分配 PCB，失败返回 `NULL`；
2. 先 `memset` 清零，再按 lab2~lab5 的原样初始化（`state=PROC_UNINIT`、`pid=-1`、`runs=0`、`kstack=0`、`need_resched=0`、`parent=NULL`、`mm=NULL`、`tf=NULL`、`pgdir=boot_pgdir_pa`、`flags=0`、`name` 清零、`exit_code=0`、`wait_state=0`、`cptr=yptr=optr=NULL`）；
3. 紧接着初始化 lab6 字段：
   `proc->rq = NULL;`
   `list_init(&proc->run_link);`
   `proc->time_slice = 0;`
   `skew_heap_init(&proc->lab6_run_pool);`
   `proc->lab6_stride = 0;`
   `proc->lab6_priority = 1;`
4. Pre-Condition：尚无进程使用该 PCB；Post-Condition：PCB 完整可交给 `kernel_thread()`/`do_fork()` 使用，但不在任何队列里；
5. `lab6_priority` 默认 1（与 `lab6_set_priority(0)` 的语义一致），`rq=NULL` 表示不在就绪队列，`time_slice=0` 表示尚未获得时间片。
````

### 提示词 1：实现 Stride 调度模块

> 在 `kern/schedule/default_sched_stride.c` 的 `//lab6 function3 YOUR CODE` 处实现六个接口与 `stride_sched_class`。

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

**生成的代码出了什么问题、怎么解决的：**

> 提示词 0：无 — 六个字段的初值都很直接，主要是确认"只初始化、不入队"与默认优先级取 1 这两点。
>
> 提示词 1：
> - 第一版 `proc_stride_comp_f` 直接用 `p->lab6_stride < q->lab6_stride` 比较（按无符号），且 `stride_pick_next` 直接把 `lab6_priority` 当除数 → stride 回绕后大小关系会反转，`priority==0` 时除零；改为 `(int32_t)(p->lab6_stride - q->lab6_stride)` 的符号判断（任意两 stride 差不超过 `BIG_STRIDE=0x7FFFFFFF`），并把 0 优先级按 1 处理。
> - 第一版 `stride_enqueue` 里写了 `assert(list_empty(&proc->run_link))` 防重复入队 → 框架自测的 mock 进程只做 `memset` + `skew_heap_init`，没有 `list_init(&run_link)`，断言会让整树测试挂掉；删去该断言，`run_link` 不参与 Stride，斜堆节点由 `skew_heap_insert` 自己重置。
> - 第一版 `stride_pick_next` 顺手把堆顶 `dequeue` 了 → 框架 `schedule()` 之后还会 `sched_class_dequeue()`，会重复删除并让 `proc_num` 对不上；改为只选 + 更新 stride，出队交给框架。
> - `stride_init` 补上 `rq->max_time_slice = MAX_TIME_SLICE`，与 RR 的 `*_init` 保持同一套初始化约定（自测会断言该值）。

---

## 三、部分三：`schedule()` 重构与前序补回

### 提示词 0：按新框架重写 `schedule()`

> 在 `kern/schedule/sched.c` 的 `//lab4 请补充你在lab4中的代码` 处，把 lab4/lab5 的 FIFO `schedule()` 改造成"调用调度类接口"的版本。

````markdown
[PROMPT]
在 `kern/schedule/sched.c` 中 `//lab6 function1-3 2412796` 的位置实现 lab6 版的 `schedule()`：不再自己遍历 `proc_list`，而是通过调度类接口完成"当前进程入队 → 选下一个 → 出队 → 切换"，并在 `sched_init()` 中把调度类切换为 `stride_sched_class`。

[RELY]
- `kern/schedule/sched.h`：`struct sched_class`、`struct run_queue`、`MAX_TIME_SLICE`、`sched_init/schedule/wakeup_proc/sched_class_proc_tick` 声明；
- `kern/schedule/sched.c` 中框架已提供的静态内联函数：`sched_class_enqueue(proc)`（`proc != idleproc` 时才入队）、`sched_class_dequeue(proc)`、`sched_class_pick_next()`；
- `kern/schedule/default_sched.h`：`extern struct sched_class default_sched_class; extern struct sched_class stride_sched_class;`；
- `kern/process/proc.h`：`struct proc_struct` 的 `state`（`PROC_RUNNABLE`）、`need_resched`、`runs`、`context`；全局 `current`、`idleproc`；
- `kern/process/proc.c` 的 `proc_run(struct proc_struct *proc)`：更新 `current`、切 `satp`、调用 `switch_to`；
- `kern/sync/sync.h`：`local_intr_save(flag)` / `local_intr_restore(flag)`。

[GUARANTEE]
```c
void schedule(void);
// 并修改 sched_init() 中 sched_class 的赋值：default_sched_class -> stride_sched_class
```

[SPECIFICATION]
## schedule
**Pre-Condition**：`sched_class` 已指向有效的调度类，`rq` 已初始化，`current` 有效。
**Post-Condition**：`current->need_resched` 已清 0；选出了下一个进程 `next`（找不到则为 `idleproc`）；`next->runs` 加 1；`next != current` 时已通过 `proc_run(next)` 完成切换；全程在关中断的临界区内。
**Case 1**（`current->state == PROC_RUNNABLE`）：先 `sched_class_enqueue(current)` 把当前进程放回就绪队列。
**Case 2**（`sched_class_pick_next()` 返回非 NULL）：调用 `sched_class_dequeue(next)` 把选中进程取出。
**Case 3**（`pick_next` 返回 NULL，即没有可运行进程）：`next = idleproc`。
**Case 4**（`next == current`）：只 `runs++`，不调用 `proc_run`。
**Requirements**：
- 不能沿用 lab5 的"遍历 `proc_list` 找 `PROC_RUNNABLE`"写法，必须调用 `sched_class_*` 接口；
- `pick_next` 只选不出队，出队必须由 `schedule()` 调 `sched_class_dequeue(next)` 完成；
- 入队/出队/切换整体放在 `local_intr_save` / `local_intr_restore` 之间。

## sched_init 的调度类切换
**Post-Condition**：`sched_class == &stride_sched_class`；`rq->max_time_slice == MAX_TIME_SLICE`；`sched_class->init(rq)` 已调用。
**Requirements**：只改 `sched_class = &default_sched_class;` 这一行（改为 `&stride_sched_class`），保留 `cprintf("sched class: %s\n", sched_class->name);` 输出，启动时应打印 `sched class: stride_scheduler`。
````

**生成的代码出了什么问题、怎么解决的：**

第一版直接沿用 lab5 的 `schedule()`（遍历 `proc_list` 找 `PROC_RUNNABLE`）——调度类根本没被调用，RR/Stride 的入队出队全部失效；`priority` 跑起来依然像 FIFO，且自测通过但整体行为不对。第二版按框架重写：

1. **`current` 是否入队**取决于 `current->state == PROC_RUNNABLE`；`sched_class_enqueue()` 内部已对 `idleproc` 做了跳过，所以 idle 不会进队列。
2. **`pick_next` 之后必须 `dequeue`**：`pick_next` 只选不出队（这是测试断言定的约定），若 `schedule()` 忘了出队，同一进程会被重复入队，`proc_num` 失控。
3. **`next == NULL` 时退回 `idleproc`**，然后判断 `next != current` 才 `proc_run`，避免对当前进程自我切换。
4. **`sched_init()` 的切换**：不把 `sched_class` 从 `default_sched_class` 改成 `stride_sched_class`，启动日志就仍是 `sched class: RR_scheduler`，`priority` 下各进程机会均等而不是按比例。

---

## 四、迭代记录

| 轮次 | 提示词 | 出现的问题 | 如何修改提示词解决 |
|------|--------|-----------|-------------------|
| 1 | 部分一 · 提示词 0（`interrupt_handler` 更新） | 照搬 lab5 的 `interrupt_handler()`，保留 `print_ticks()`，`make grade` 时内核在第 100 个节拍（1s）panic("EOT")，而 `priority` 需要约 200 个节拍，导致输出缺失、priority 段失败 | 在提示词中明确 lab6 节拍分支只做"续期 + `ticks++` + `sched_class_proc_tick(current)`"，不调用 `print_ticks()`；不直接写 `time_slice`/`need_resched` |
| 2 | 部分一 · 提示词 1（RR 调度模块） | RR 模块的框架边界容易写错：`pick_next` 顺手出队、`RR_init` 漏设 `max_time_slice`、入队插头部变 LIFO、`dequeue` 不清 `proc->rq`/不改 `proc_num` | 在提示词 SPECIFICATION 中写死：`init` 设置 `max_time_slice`、`enqueue` 用 `list_add_before` 插队尾并补时间片、`pick_next` 只选不出队、`dequeue` 用 `list_del_init` 后置 `rq=NULL` 且 `proc_num--` |
| 3 | 部分二 · 提示词 0/1（`alloc_proc` 更新 + Stride） | `pick_next` 按无符号直接比较 stride、缺 `priority==0` 保护；`enqueue` 断言 `run_link` 为空导致框架 mock 失败；`pick_next` 内出队与 `schedule()` 重复 | 在提示词里写入硬性要求："溢出用带符号差值比较 / 0 优先级按 1 / `pick_next` 不出队 / `enqueue` 不依赖 `list_init(run_link)` / `stride_init` 设置 `max_time_slice`" |
| 4 | 部分三 · 提示词 0（`schedule()` 重写） | 沿用 lab5 的 `schedule()` 直接遍历 `proc_list`，调度类接口完全没被调用；`sched_init()` 忘记切到 `stride_sched_class`，`priority` 仍是 RR 输出 | 在 `[GUARANTEE]` / `[SPECIFICATION]` 中写明必须调用 `sched_class_enqueue/pick_next/dequeue`、`pick_next` 不出队、`next == NULL` 退回 `idleproc`、`next != current` 才切换，并把 `sched_init()` 的切换列为单独要求与验收点 |
