# Lab 6 任务分工说明

> 本文件是本小组的内部工作文档，用于明确 lab6 三个部分的负责人、具体工作内容与交付要求。
> 仓库：<https://github.com/YSY-yt/os-lab-2026>　分支：`lab6`
> 实验指导书：<http://oslab.mobisys.top/lab2026/_book/lab6/lab6.html>
> **✅ 本实验已完成**：`make grade` 得分 **60/60**（RR 自测 10 + Stride 自测 10 + `priority` 输出 30 + 内核自检 10）。
> 终版提交：`lab6` 分支 `8fb0a9a`。下文的"准备阶段""编译不过"等表述均指**开工时的初始状态**，留作记录。

---

## 零、先读这一节

### 0.1 分工总览

| | 部分一 | 部分二 | 部分三 |
|---|---|---|---|
| **主题** | 时钟节拍更新 + Round-Robin | PCB 调度字段 + Stride | `schedule()` 重构、前序补回与收口 |
| **覆盖模块** | 功能模块一（任务二）+ 功能模块二 | 功能模块一（任务一）+ 功能模块三 | 功能模块一（理解题）+ 框架衔接 |
| **要写/改的代码** | `trap.c` 的 `interrupt_handler` 更新；`default_sched.c` 的 RR 五个接口 + `default_sched_class` | `proc.c` 的 `alloc_proc` 调度字段；`default_sched_stride.c` 的六个接口 + `stride_sched_class` | `sched.c` 的 `schedule()` 重写；`sched_init()` 切换到 stride |
| **还要补回** | `trapentry.S`、`trap.c`、`syscall.c` | `proc.c`（**整文件**）、`default_pmm.c` | `switch.S`、`pmm.c`、`vmm.c` |
| **对应测试** | `[Test RR Scheduler] PASS` | `[Test Stride Scheduler] PASS` | `priority` 程序的输出与总分 |
| **负责人** | 2413628-黄乐仁 | 2410868-孙锘梵 | 2412796-杨斯源（组长） |

**⚠️ 本实验的特殊点：`kern/process/proc.c` 是整文件空壳。**

lab6 的 `proc.c` 只保留了 `set_proc_name` / `get_pid` / `find_proc` / `setup_kstack` 等辅助函数，以及 `lab6_set_priority()` 和 `KERNEL_EXECVE` 宏；**`alloc_proc`、`proc_init`、`kernel_thread`、`do_fork`、`copy_mm`、`copy_thread`、`do_exit`、`do_yield`、`do_kill`、`do_wait`、`do_execve`、`load_icode`、`kernel_execve`、`init_main`、`user_main`、`proc_run`、`cpu_idle` 全都不在**。需要把 lab5 分支 `code/kern/process/proc.c` 的这部分整体搬回来，再做 lab6 的 `alloc_proc()` 更新。这是本实验里最容易被低估的一块工作量。

### 0.2 提交规范（老师要求，不可违反）

- 一次实验一个分支：lab6 的成果**全部提交到 `lab6` 分支**，不要提交到 `main`。
- `lab6` 分支根目录下必须是两个文件夹：`code/` 与 `report/`。
- `report/` 下必须包含 `report.md`、`prompt.md`、`images/`。
- 报告图片一律用相对路径，例如 `./images/lab6_grade.png`。
- **保留 `labN` 与 `YOUR CODE` 注释，并把 `YOUR CODE` 替换为自己的学号。**

### 0.3 环境：已经替你们适配好了

`lab6` 分支的代码已预先修好五处，直接 `make` 即可：

| 已做的改动 | 原因 |
|---|---|
| `Makefile`、`tools/grade.sh`：`-device loader,...` → **`-kernel bin/ucore.img`** | QEMU ≥ 8 自带 OpenSBI 是 `fw_dynamic`，跳转地址必须由 QEMU 告知；否则内核永不执行、测试恒为 0 |
| `kern/init/entry.S`：启动页表补回**低 1G 恒等映射** | 打开分页瞬间 PC 还在物理地址 `0x8020xxxx`，这一页没映射会立即取指页错误 |
| `kern/mm/kmalloc.c`：`kva2page(kva)` → `kva2page((void *)kva)` | 新版 GCC 下 `-Wint-conversion` 直接报错 |
| `Makefile`：GDB 命令自动探测 `riscv64-unknown-elf-gdb` / `gdb-multiarch` | apt 仓库里没有前者 |
| `tools/grade.sh`：不设 GDB 断点，改为**轮询串口日志、输出连续 3 秒不增长就收尾** | 原脚本按老平台约定推导断点地址，riscv64 上不可用 |

另外：lab6 的 zip 里**自带 `bin/` 和 `obj/`**（老师那边编译出的产物），已经删掉了，不要把它们提交进来。

**三条避坑提醒：**

1. **必须在交互式 Ubuntu 终端里跑 `make`**（非交互 shell 拿不到工具链 `PATH`）。
2. **退出 QEMU**：按住 `Ctrl` 再按 `a`，都松开后单独按 `x`。
3. **分支刚建好时编译不过**——十一处 lab2~lab5 空缺 + `proc.c` 空壳 + 两个调度模块为空。**这是预期的**。（现已全部补齐，`make` 零错误通过、`make grade` 60/60。）

### 0.4 自动评分是怎么打的

`make grade` 只跑**一个**用户程序：`priority`。`tools/grade.sh` 的 `default_check` 分四段，共 **60 分**：

| 检查项 | 分值 | 通过标志 |
|---|---|---|
| RR 调度器自测 | 10 | `[Test RR Scheduler] PASS` |
| Stride 调度器自测 | 10 | `[Test Stride Scheduler] PASS` |
| `priority` 程序输出 | 30 | `kernel_execve: pid = 2, name = "priority".`、`main: fork ok,now need to wait pids.`、`set priority to 5`～`1`、`all user-mode processes have quit.`、`init check memory pass.`，且**不得**出现 `user panic at` |
| 内核启动自检 | 10 | `default_pmm_manager`、`check_alloc_page/check_pgdir/check_boot_pgdir`、`kmalloc_init`、`check_vma_struct/check_vmm`、`++ setup timer interrupts` |

> `[Test RR Scheduler]` / `[Test Stride Scheduler]` 由 `tools/inject.py` 注入到 **`sched_init()` 末尾**——所以 `sched_init` 的签名不能改。

**测试里的硬性断言（直接决定实现细节）**：

```c
// RR
assert(strcmp(default_sched_class.name, "RR_scheduler") == 0);
default_sched_class.init(&zeroed_rq);
assert(zeroed_rq.proc_num == 0);
assert(zeroed_rq.max_time_slice == MAX_TIME_SLICE);   // ← init 里必须自己设！
mock_proc.time_slice = 0;
enqueue(&rq, &mock_proc);
assert(mock_proc.time_slice == MAX_TIME_SLICE);        // ← enqueue 里补时间片
assert(pick_next(&rq) != NULL);                        // ← pick_next 不出队
mock_proc.time_slice = 1; proc_tick(&rq, &mock_proc);
assert(mock_proc.time_slice == 0 && mock_proc.need_resched == 1);
dequeue(&rq, &mock_proc); assert(rq.proc_num == 0);

// Stride
assert(strcmp(stride_sched_class.name, "stride_scheduler") == 0);
stride_init(&zeroed_rq); assert(rq.proc_num == 0 && rq.lab6_run_pool == NULL);
// 两个 mock 进程：stride 0/priority 1，stride 100/priority 2
assert(pick_next(&rq)->pid == 101);                    // ← 选 stride 最小者
assert(mock1.lab6_stride > 0);                         // ← pick_next 里更新 stride
```

### 0.5 三部分互相耦合

**（1）编译依赖**

- `sched.c` 的 `schedule()`（部分三）和 `sched_init()` 会引用 `default_sched_class` / `stride_sched_class`（部分一、二）→ 两个调度模块不写，链接失败；
- `proc.c`（部分二）不补回 → `proc_init` 等符号缺失，链接失败；
- `default_pmm.c` / `pmm.c` / `vmm.c` / `trap.c` / `syscall.c` 不补回 → 编译失败。

**（2）框架衔接：`schedule()` 必须改**

lab5 的 `schedule()` 是"自己遍历 `proc_list` 选 FIFO"，lab6 必须改成"调调度类接口"：

```
current->need_resched = 0
  → current 可运行则 sched_class_enqueue(current)
  → next = sched_class_pick_next()
  → next 存在则 sched_class_dequeue(next)
  → next 为空则退回 idleproc
  → next != current 则 proc_run(next)
```

同时 `sched_init()` 里的 `sched_class = &default_sched_class;` 最后要改成 `&stride_sched_class`（部分三负责改，和部分二协调）。

**（3）谁改哪些文件**

| 部分 | 改动的文件 |
|---|---|
| 部分一 | `kern/trap/trap.c`、`kern/trap/trapentry.S`、`kern/syscall/syscall.c`、`kern/schedule/default_sched.c` |
| 部分二 | `kern/process/proc.c`、`kern/mm/default_pmm.c`、`kern/schedule/default_sched_stride.c` |
| 部分三 | `kern/schedule/sched.c`、`kern/process/switch.S`、`kern/mm/pmm.c`、`kern/mm/vmm.c` |

**（4）建议顺序**：部分二先把 `proc.c` 整文件搬回（让树能编过）→ 部分一补 trap/syscall、写 RR → 部分三补 pmm/vmm/switch、改 `schedule()` → 部分二写 Stride、切换调度类 → 集成验证。

### 0.6 关于"补回 lab2~lab5 代码"

lab5 分支的 `code/` 是完整参考实现，直接对照搬。补回时注意：

- `default_pmm.c` 的管理器叫 `default_pmm_manager`，测试函数 `basic_check` / `best_fit_check` 由框架提供，**不要重复实现**；
- `trapentry.S` 的 `RESTORE_ALL` 要用 lab5 的版本（含 `sscratch` 维护）；
- `proc.c` 搬回来后，**保留** lab6 文件里已有的 `lab6_set_priority()` 和 `KERNEL_EXECVE` 宏。

---

## 一、部分一：时钟节拍更新 + Round-Robin

**负责人：2413628-黄乐仁**

### 1.1 你要交付什么

| 交付物 | 位置 | 要求 |
|---|---|---|
| `interrupt_handler()` 更新 | `code/kern/trap/trap.c` 的 `//lab6 function1-2` | 时钟分支调用 `sched_class_proc_tick(current)` |
| RR 五个接口 + `default_sched_class` | `code/kern/schedule/default_sched.c` 的 `//lab6 function2` | 通过 `[Test RR Scheduler]` |
| 补回 `trapentry.S` / `trap.c` / `syscall.c` | 对应 `//lab3` `//lab5` 标记处 | 编译通过 |
| 报告「功能模块二」 | `report/report.md` | 含最终提示词、迭代过程 |
| 提示词 | `report/prompt.md` 第一节 | 四段式 |

### 1.2 实现要点

**`interrupt_handler()` 的时钟分支**

```c
case IRQ_S_TIMER:
    clock_set_next_event();          // ① 先续期
    ticks++;                         // ② 计数
    if (current != NULL) {
        sched_class_proc_tick(current);   // ③ 把节拍交给调度类
    }
    break;
```

> ⚠️ **不要再调用 `print_ticks()`**（lab3~lab5 的 `if (ticks % TICK_NUM == 0) print_ticks();` 要删掉）。
> 原因：`print_ticks()` 在 `DEBUG_GRADE` 下会 `panic("EOT: kernel seems ok.")`，而 `make grade` 是带 `-DDEBUG_GRADE` 跑的；lab6 的 `priority` 程序要跑约 200 个 tick（约 2 秒），到第 100 个 tick 就会被 `print_ticks()` 提前 panic，导致 `all user-mode processes have quit.` / `init check memory pass.` 缺失、直接扣 30 分。这一点已在组长机器上用临时补全的代码实测确认（去掉 `print_ticks()` 后 `make grade` 60/60）。

> 不要在中断里直接写"时间片减一"，那是调度类的职责；`sched_class_proc_tick` 内部会对 `idleproc` 直接置 `need_resched`。

**RR 模块**

```c
static void RR_init(struct run_queue *rq) {
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;   // ★ 测试直接断言，必须设
}
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc) {
    assert(list_empty(&proc->run_link));
    if (proc->time_slice <= 0) proc->time_slice = rq->max_time_slice;
    proc->rq = rq;
    list_add_before(&rq->run_list, &proc->run_link);   // 加到队尾
    rq->proc_num++;
}
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc) {
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}
static struct proc_struct *RR_pick_next(struct run_queue *rq) {
    list_entry_t *le = list_next(&rq->run_list);
    if (le == &rq->run_list) return NULL;
    return le2proc(le, run_link);          // ★ 只选不出队
}
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc) {
    if (proc->time_slice > 0) proc->time_slice--;
    if (proc->time_slice == 0) proc->need_resched = 1;
}
struct sched_class default_sched_class = {
    .name = "RR_scheduler",
    .init = RR_init, .enqueue = RR_enqueue, .dequeue = RR_dequeue,
    .pick_next = RR_pick_next, .proc_tick = RR_proc_tick,
};
```

### 1.3 验收标准

- `[Test RR Scheduler] PASS`
- `priority` 程序在 RR 下能跑完（不要求比例）

### 1.4 完成标准（自检）

- [x] RR 自测通过，`name == "RR_scheduler"`
- [x] `init` 设置 `max_time_slice = MAX_TIME_SLICE`
- [x] `enqueue` 补时间片、维护 `proc->rq` 与 `proc_num`
- [x] `pick_next` 不出队
- [x] `proc_tick` 到时置 `need_resched`
- [x] 注释保留、`YOUR CODE` 换成学号

### 1.5 易错点

- ❌ `RR_init` 只 `list_init` 不设 `max_time_slice` → 测试在第一段就失败。
- ❌ `pick_next` 里顺手出队 → `schedule()` 再出队时链表已空/重复删除。
- ❌ `enqueue` 用 `list_add` 加到头 → 变成栈（LIFO），轮转失效。
- ❌ 忘记 `proc->rq = rq` → 出队/时间片更新时找不到队列。

---

## 二、部分二：PCB 调度字段 + Stride

**负责人：2410868-孙锘梵**

### 2.1 你要交付什么

| 交付物 | 位置 | 要求 |
|---|---|---|
| `proc.c` 整文件补回 | `code/kern/process/proc.c` | 从 lab5 搬回全部进程管理函数 |
| `alloc_proc()` 的 lab6 更新 | `//lab6 function1-1` | 初始化 6 个调度字段 |
| Stride 六个接口 + `stride_sched_class` | `code/kern/schedule/default_sched_stride.c` | 通过 `[Test Stride Scheduler]` |
| 补回 `default_pmm.c` | 对应 `//lab2` 标记 | 编译通过 |
| 报告「功能模块三」 | `report/report.md` | 含最终提示词、迭代过程 |
| 提示词 | `report/prompt.md` 第二节 | 四段式 |

### 2.2 实现要点

**`alloc_proc()` 的调度字段**

```c
proc->rq = NULL;
list_init(&proc->run_link);
proc->time_slice = 0;
skew_heap_init(&proc->lab6_run_pool);
proc->lab6_stride = 0;
proc->lab6_priority = 1;     // 默认优先级 1（0 会在 pass 计算时被当 1）
```

**Stride 模块**

```c
#define BIG_STRIDE 0x7FFFFFFF

static int proc_stride_comp_f(void *a, void *b) {
    struct proc_struct *p = le2proc(a, lab6_run_pool);
    struct proc_struct *q = le2proc(b, lab6_run_pool);
    int32_t c = (int32_t)(p->lab6_stride - q->lab6_stride);   // ★ 带符号差值比较
    return (c > 0) ? 1 : ((c == 0) ? 0 : -1);
}
```

| 接口 | 要点 |
|---|---|
| `stride_init` | `list_init(&rq->run_list)`、`rq->lab6_run_pool = NULL`、`rq->proc_num = 0`、`rq->max_time_slice = MAX_TIME_SLICE` |
| `stride_enqueue` | 时间片补满 → `proc->rq = rq` → `skew_heap_insert(rq->lab6_run_pool, &proc->lab6_run_pool, proc_stride_comp_f)` → `proc_num++` |
| `stride_dequeue` | `skew_heap_remove(...)` → `proc->rq = NULL` → `proc_num--` |
| `stride_pick_next` | 空堆返回 `NULL`；取堆顶 → `priority = max(priority,1)` → `lab6_stride += BIG_STRIDE / priority` → 返回 |
| `stride_proc_tick` | 与 RR 相同：递减时间片，到 0 置 `need_resched` |

**为什么用带符号差值比较**：`lab6_stride` 是 32 位无符号数，溢出后直接比较会错；但两个 stride 之差不会超过 `BIG_STRIDE`（≤ 0x7FFFFFFF），把差值当 `int32_t` 看符号就能得到正确的大小关系。

### 2.3 验收标准

- `[Test Stride Scheduler] PASS`
- `priority` 程序里各子进程 `acc` 与优先级成正比

### 2.4 完成标准（自检）

- [x] Stride 自测通过，`name == "stride_scheduler"`
- [x] `pick_next` 选出 stride 最小者并更新其 stride
- [x] 溢出比较正确（带符号差值）
- [x] `proc.c` 补回后 `priority` 能跑到用户态
- [x] 注释保留、`YOUR CODE` 换成学号

### 2.5 易错点

- ❌ 直接比较 `uint32_t` stride → 溢出后选错进程。
- ❌ `pick_next` 忘记更新 stride → 同一进程被反复选中，其他进程饿死。
- ❌ `skew_heap_remove` 之后忘了 `proc_num--`。
- ❌ `alloc_proc` 漏初始化 `lab6_run_pool` → 斜堆插入时踩到未初始化指针。
- ❌ 搬 `proc.c` 时把 `lab6_set_priority` 覆盖掉。

---

## 三、部分三：`schedule()` 重构、前序补回与收口

**负责人：2412796-杨斯源（组长）**

### 3.1 你要交付什么

| 交付物 | 位置 | 要求 |
|---|---|---|
| `schedule()` 重写 | `code/kern/schedule/sched.c` 的 `//lab4 请补充` | 改为调用调度类接口 |
| `sched_init()` 切换调度类 | 同文件 | 最后一行 `sched_class = &stride_sched_class` |
| 补回 `switch.S` / `pmm.c` / `vmm.c` | 对应标记 | 编译通过 |
| 功能模块一理解题（6 小问） | `report/report.md` | 逐条作答 |
| 报告 3.1/3.2/五/六节、`prompt.md` 汇总 | `report/` | 收口 |
| 全量验证 | `make grade` + 截图 | 收口 |

### 3.2 实现要点

**`schedule()`（lab6 版本）**

```c
void schedule(void) {
    bool intr_flag;
    struct proc_struct *next = NULL;
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;
        if (current->state == PROC_RUNNABLE) {
            sched_class_enqueue(current);          // 当前进程回队
        }
        if ((next = sched_class_pick_next()) != NULL) {
            sched_class_dequeue(next);             // 选中的出队
        }
        if (next == NULL) next = idleproc;
        next->runs++;
        if (next != current) proc_run(next);
    }
    local_intr_restore(intr_flag);
}
```

> 与 lab5 的区别：不再自己遍历 `proc_list`，也不再判断 `current == idleproc` 的起点——这些策略全部交给调度类。

**`sched_init()` 切换**：把 `sched_class = &default_sched_class;` 改成 `&stride_sched_class`；启动时打印 `sched class: stride_scheduler`。

### 3.3 验收标准

- `make qemu` 打印 `sched class: stride_scheduler`
- `make grade` 60/60

### 3.4 完成标准（自检）

- [x] `schedule()` 不再直接遍历进程链表
- [x] `sched_init()` 指向 `stride_sched_class`
- [x] `pmm.c` / `vmm.c` / `switch.S` 补回后编译通过
- [x] 理解题 6 小问全部作答
- [x] 报告无占位、图片齐全

### 3.5 易错点

- ❌ 沿用 lab5 的 `schedule()` → 调度类根本没被调用，RR/Stride 的入队出队全部失效。
- ❌ `pick_next` 之后忘记 `dequeue` → 同一进程被重复入队，`proc_num` 失控。
- ❌ `sched_init` 忘了切 stride → `priority` 输出里还是 `RR_scheduler`。

---

## 四、收口清单（提交前逐条打勾）

### 代码

- [x] `cd code && make clean && make` 编译通过且无警告
- [x] `make qemu` 打印 `sched class: stride_scheduler`，`priority` 程序正常输出
- [x] `make grade` 60/60（RR 与 Stride 两个自测都 PASS）
- [x] 十一处 lab2~lab5 代码已补回；四处 `lab6 functionN` 已填并替换为学号
- [x] `proc.c` 已恢复完整进程管理代码
- [x] `bin/`、`obj/` 未被提交

### 报告

- [x] 六节齐全，**全文无"待填写"**
- [x] 功能模块一的三道理解题（6 小问）已作答
- [x] 每个功能模块都有「最终提示词」**和**「实现迭代过程」
- [x] 知识点对应表、未覆盖清单已写
- [x] Challenge 说明（做了/没做）
- [x] 三处「负责人」已署名，分工表与完成日期已填

### 提示词与图片

- [x] `prompt.md` 三节齐全，迭代记录表已填
- [x] `report/images/` 下有 `lab6_qemu.png` 与 `lab6_grade.png`

### 分支

- [x] 成果在 `lab6` 分支，根下只有 `code/` 与 `report/`
- [x] 已 `git push`

---

## 五、命令速查

```bash
cd ~/os-lab-2026/code          # 组长机器上是 /mnt/d/os-lab-2026/code

make                    # 编译
make qemu               # 运行（退出：Ctrl+A 松开再按 x）
make grade              # 自动评分（priority 程序，60 分）
make clean

make debug / make gdb   # 调试（两个终端）
pkill -f qemu-system-riscv64

git pull && git add -A && git commit -m "lab6: ..." && git push
```

---

## 六、参考：lab6 官方要求原文

**实验目的**（`lab6_1_goals.html`）：

> - 理解操作系统的调度管理机制
> - 熟悉 ucore 的系统调度器框架，实现缺省的 Round-Robin 调度算法
> - 基于调度器框架实现一个（Stride Scheduling）调度算法来替换缺省的调度算法

**练习**（`lab6_2_1_exercises.html`）——三个功能模块，**均要求设计提示词借助 AI 完成**：

> **功能模块一：调度器框架准备、代码更新与理解**
> - 任务一：更新 `alloc_proc()`（`rq` / `run_link` / `time_slice` / `lab6_run_pool` / `lab6_stride` / `lab6_priority`）
> - 任务二：更新 `interrupt_handler()`（`sched_class_proc_tick(current)`）
> - 任务三：理解题（六小问）
>
> **功能模块二：Round Robin 调度算法**：`RR_init` / `RR_enqueue` / `RR_dequeue` / `RR_pick_next` / `RR_proc_tick`
>
> **功能模块三：Stride Scheduling 调度算法**：`proc_stride_comp_f` / `stride_init` / `stride_enqueue` / `stride_dequeue` / `stride_pick_next` / `stride_proc_tick`

**扩展练习**：

> - Challenge 1：实现 FIFO、SJF 等其他基本调度算法并定量比较
> - Challenge 2（不计成绩）：实现 Linux CFS

**报告要求**（`lab6_5_labs_requirement.html`）：

> 1. 基于 markdown 格式完成实验报告，以文本说明为主。
> 2. 说明自己对本章节整体逻辑的理解。
> 3. 说明自己对每个功能的核心函数或功能模块的理解。
> 4. 说明每个练习的 spec 是怎么写的，prompt 是怎么写的。
> 5. 说明在使用提示词让 AI 生成代码的过程中出现了什么 bug，以及你是怎么解决的。
> 6. 列出本实验中重要的知识点及与 OS 原理的对应关系。
> 7. 列出 OS 原理中很重要、但在本实验中没有对应上的知识点。
>
> 注意有"lab6"的注释，代码中所有需要完成的地方都有"lab6"和"YOUR CODE"的注释，请在提交时特别注意保持注释，并将"YOUR CODE"替换为自己的学号。

---

## 七、完成记录

| 部分 | 负责人 | 完成内容 | 提交 |
|---|---|---|---|
| 部分一 | 2413628-黄乐仁 | `interrupt_handler` 时钟节拍交给 `sched_class_proc_tick(current)`（并去掉 `print_ticks()`）；`default_sched.c` 的 RR 五接口 + `default_sched_class`；补回 `trapentry.S`、`trap.c`、`syscall.c` | `734392f` |
| 部分二 | 2410868-孙锘梵 | `proc.c` 整文件搬回 + `alloc_proc()` 六个调度字段；`default_pmm.c` 搬回；`default_sched_stride.c` 的 Stride 六接口 + `stride_sched_class` | `e43b405`、`40d81a9`、`9fa568b`、`c8c64fe`、`b0b0d65` |
| 部分三 | 2412796-杨斯源 | `schedule()` 按框架重写、`sched_init()` 切 `stride_sched_class`；补回 `switch.S`、`pmm.c`、`vmm.c`；报告 3.1/3.2/理解题/五/六节与 `prompt.md` 汇总；集成验证与收口 | `8bd68e4`、`82d8201`、`f33b2f1`、`d6d9588`、`8fb0a9a` |

**最终验证**

- `make` 编译通过（唯一一条警告来自 `user/testbss.c` 故意越界访问的测试代码）
- `make qemu`：`sched class: stride_scheduler` → `kernel_execve: pid = 2, name = "exit".` → fork/wait/exit 输出 → `init check memory pass.`
- `make grade`：**60/60**（`[Test RR Scheduler] PASS`、`[Test Stride Scheduler] PASS`、`priority` 输出检查 OK）
- `priority`：各子进程 `acc` 随优先级单调增加（`412000 → 696000 → 936000 → 1136000 → 1356000`）

**收口阶段补充**

1. `Makefile` 的 `qemu`/`debug` 建分支时替换静默失败（仍是 `-device loader`），导致 `make qemu` 下 `Domain0 Next Address = 0x0`；已改为 `-kernel`（`05b8549`）。
2. 时钟分支必须去掉 `print_ticks()`：`DEBUG_GRADE` 下会在第 100 个 tick `panic("EOT")`，而 `priority` 需要约 200 tick（已在任务二加上警告）。
3. 报告中补充 Stride 的两段指导书要求分析（提示词描述分析、时间片与优先级成正比的证明）与任务一/任务二的提示词引用；`prompt.md` 迭代记录按部分重排。
