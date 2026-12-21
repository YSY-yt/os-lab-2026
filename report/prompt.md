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

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

### 提示词 1：实现 Round-Robin 调度模块

> 在 `kern/schedule/default_sched.c` 的 `//lab6 function2 YOUR CODE` 处生成五个接口与 `default_sched_class`。

````markdown
[PROMPT]

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

**生成的代码出了什么问题、怎么解决的：**

> **待填写（负责人：黄乐仁）**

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

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

**生成的代码出了什么问题、怎么解决的：**

> **待填写（负责人：杨斯源）**

---

## 四、迭代记录

| 轮次 | 提示词 | 出现的问题 | 如何修改提示词解决 |
|------|--------|-----------|-------------------|
| 1 | 部分二 提示词 0/1 初版 | `pick_next` 按无符号直接比较 stride、缺 `priority==0` 保护；`enqueue` 断言 `run_link` 为空导致框架 mock 失败；`pick_next` 内出队与 `schedule()` 重复 | 在提示词里写入硬性要求："溢出用带符号差值比较 / 0 优先级按 1 / `pick_next` 不出队 / `enqueue` 不依赖 `list_init(run_link)` / `stride_init` 设置 `max_time_slice`" |
