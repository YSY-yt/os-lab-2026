# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 5: 用户程序（系统调用 / 第一个用户进程 / 进程复制 / 进程控制） |
| **小组成员** | 2412796-杨斯源（组长）、2413628-黄乐仁、2410868-孙锘梵 |
| **完成日期** | 2026-12-03 |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2412796-杨斯源（组长） | 部分三：复制用户进程（`do_fork` / `copy_mm` / `dup_mmap` / `copy_range`）+ 其余系统调用（`do_exit` / `do_yield` / `do_kill`）+ 收口与验证 |
| 2413628-黄乐仁 | 部分一：用户态系统调用（`RESTORE_ALL` 扩展 / `exception_handler` / `syscall` / 九个 `sys_*`） |
| 2410868-孙锘梵 | 部分二：创建加载第一个用户进程（`init_main` / `user_main` / `kernel_execve` / `do_execve` / `load_icode` / `do_wait`） |

实验报告如何分工？

报告的撰写按上表划分：各功能模块由其负责人撰写对应章节；实验环境、总结与收获及 `prompt.md` 的汇总由部分三负责人负责；最后经统一校对格式与图片引用后提交。

---

## 一、实验目的

本实验的主要目的是：

1. **理解用户态与内核态的切换**：掌握 `ecall` 触发的用户态系统调用如何进入内核、`exception_handler` 如何识别 `CAUSE_USER_ECALL`、以及返回时如何从内核态 `sret` 回用户态。
2. **掌握系统调用的分发与实现**：理解 `syscall()` 如何从 `trapframe` 取系统调用号与参数、九个 `sys_*` 如何把统一编号翻译成具体内核语义，以及返回值如何写回用户寄存器。
3. **掌握 ELF 程序的装载**：理解 `load_icode()` 如何解析 ELF、建立用户地址空间（`mm_map` / `page_insert`）、装代码段与数据段、建用户栈并设置 `trapframe`。
4. **理解进程复制**：掌握 `do_fork` / `copy_mm` / `dup_mmap` / `copy_range` 如何按 VMA 粒度、再按页粒度复制父进程的地址空间。
5. **理解进程生命周期**：掌握 `do_exit` / `do_wait` / `do_yield` / `do_kill` 如何配合父子关系、僵尸态与调度器完成退出与回收。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2412796-杨斯源 | Claude Code（终端 Agent） | DeepSeek V4 Flash | |
| 2413628-黄乐仁 | Claude Code（终端 Agent） | DeepSeek V4 Flash | |
| 2410868-孙锘梵 | DeepSeek Harness | DeepSeek v4.1-Flash | |

**运行环境：**

| 组件 | 版本 / 包名 | 用途 |
|------|-------------|------|
| 操作系统 | Ubuntu 24.04.5 LTS（WSL2） | 日常构建与测试 |
| 交叉编译器 | `riscv64-unknown-elf-gcc` 15.1.0（`~/riscv-lab/riscv-elf-toolchains`） | `make qemu` / `make grade` |
| 模拟器 | `qemu-system-riscv64` 8.2.2（apt 包 `qemu-system-misc`） | 日常运行 |
| 调试器 | `gdb-multiarch` 15.1 | 客户机调试 |
| 操作系统（§5.3 双 GDB） | Ubuntu 22.04（WSL2，主机名 `DESKTOP-R9J5KBR`） | 仅 §5.3 的宿主机视角调试 |
| 交叉编译器（§5.3 双 GDB） | `riscv64-unknown-elf-gcc` 10.2.0 + binutils 2.35.1（apt 包 `gcc-riscv64-unknown-elf 10.2.0-0ubuntu1`） | 仅 §5.3 的内核构建 |
| 模拟器（§5.3 双 GDB） | QEMU 8.2.2 源码构建（`--enable-debug`，保留符号） | 仅 §5.3 的宿主机 GDB 断点 |
| 调试器（§5.3 双 GDB） | `gdb` 12.1（Ubuntu 22.04 apt） | 仅 §5.3 的宿主机 attach |

> **两套工具链的说明**：日常构建用 15.1.0；§5.3 的双 GDB 调试为便于在 QEMU 内部按函数名下断点，另用 Ubuntu 22.04 的 apt 交叉工具链 10.2.0 重新构建了内核。两者编译同一份源码，**符号地址整体相差 `0xc4`**（如 `__alltraps`：`0xffffffffc0200d10` vs `0xffffffffc0200dd4`），相对布局完全一致（`__trapret - __alltraps = 0x70`、`sret = __trapret + 0x5a`），属于编译器代码生成差异。§5.3 中的绝对地址均对应 10.2.0 构建，复现时请以自己 `bin/kernel` 的 `nm` 输出与反汇编为准。

**本实验做的环境适配**（与 lab2~lab4 同源，已提交在 `code/` 内）：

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

本章要解决的问题是"**怎样让内核第一次把 CPU 交给用户程序，并持续为用户程序服务**"。lab4 结束时，系统里只有内核线程，所有代码都在 S 态跑、共享一张内核页表；本章要在这之上加出一个 U 态的执行环境。围绕这个目标，有四条互相咬合的主线：

**第一条是"进入内核的入口"——系统调用。** 用户程序不能直接调用内核函数，只能把系统调用号放进 `a0`、参数放进 `a1`~`a5`，然后执行 `ecall`。硬件把这条指令变成一次异常：`scause = CAUSE_USER_ECALL`，`sepc` 指向 `ecall` 本身。内核的 `exception_handler` 认出这种异常，把 `epc` 前移 4 字节（避免返回后重复执行），再交给 `syscall()` 按号分发。

**第二条是"第一次进入用户态"。** 内核线程 `init_main` 创建 `user_main`，`user_main` 调用 `kernel_execve` 把内嵌在镜像里的 ELF 交给 `do_execve`；`load_icode` 建立全新的用户地址空间（代码段、数据段、用户栈），并把 `current->tf` 填成"用户入口 + 用户栈顶 + SPP=0"；最后 `kernel_execve` 直接跳到 `__trapret`，借通用的异常返回路径 `sret` 回到 U 态。**这一步是整章的分水岭**：在此之前系统只会跑内核线程，在此之后才有了真正的用户进程。

**第三条是"复制用户进程"。** `fork` 不能只复制 PCB，还要复制地址空间：`do_fork → copy_mm → dup_mmap → copy_range`，先按 VMA 把区间复制过去，再按页把内容拷到新物理页、在新页表里建立带 `PTE_U` 的映射。子进程由此拥有独立的执行实体与独立的地址空间，父进程的修改不再影响它。

**第四条是"进程怎么结束、怎么回收"。** `do_exit` 释放用户地址空间、把进程置为 `PROC_ZOMBIE`、唤醒等待的父进程；`do_wait` 在父进程侧回收僵尸子进程；`do_yield` 主动让出 CPU；`do_kill` 置 `PF_EXITING` 让目标进程在下一个检查点退出。四者与调度器一起，把进程生命周期的闭环补上。

把这四条串起来，就是本章的完整调用链：

```
用户程序：ld a0, 系统调用号；ld a1..a5, 参数；ecall
   → 硬件：sepc=ecall 地址，scause=CAUSE_USER_ECALL，SPP=0
   → __alltraps → SAVE_ALL（构造 36 slot trapframe）
   → trap → trap_dispatch → exception_handler
        → epc += 4 → syscall() → syscalls[num](arg) → do_*
   → __trapret → RESTORE_ALL（恢复用户 sp、sstatus，重设 sscratch）→ sret
   → 回到用户程序的下一条指令，返回值在 a0
```

其中"第一次进入用户态"走的是同一条返回路径，只是入口不同：`kernel_execve` 没有现成的用户态 trap 可以返回，于是它手工把 `current->tf` 摆好、直接跳 `__trapret`——这正是本章最巧妙的一处设计。

### 3.2 功能的逐步实现

本章按如下顺序逐步实现，每一步都为下一步提供前提：

1. **先把 lab2/3/4 的代码补回来。**
   → 为什么最先做？本实验依赖前三次实验，代码里有八处标好的空缺；不补则编译、链接都过不去。特别是 `page_init()`，没有它内核连物理内存都管不起来。

2. **扩展 `RESTORE_ALL`，让它支持用户态返回。**
   → 为什么紧接着做？lab3 的版本适用于"纯内核"系统：Trap 只在内核内部发生，`sscratch` 的值不需要维护。一旦 Trap 来自用户态，`SAVE_ALL` 是靠 `sscratch` 拿到内核栈指针的，返回用户态前必须把 `sscratch` 重新指到内核栈顶，否则下一次用户 Trap 会写到错误的地方。这一步不做，后面所有用户态代码都会在第二次陷入时崩掉。

3. **打通系统调用的入口与分发。**
   → 为什么先做这个？它是用户态与内核之间唯一的通道。`exception_handler` 的 `CAUSE_USER_ECALL` 分支 + `syscall()` 的分发表 + 九个 `sys_*` 落地后，用户程序才能"请求"内核做事；后续的 fork/exec/wait 都要通过它被调用。

4. **装载 ELF 并跑起第一个用户进程。**
   → 为什么排在复制之前？在能创建"第二个"进程之前，必须先把"第一个"进程跑起来：`load_icode` 建立用户地址空间、`kernel_execve` 借 `__trapret` 切到 U 态。这一步同时验证了地址空间的建立能力，为后面的复制打基础。

5. **实现进程复制。**
   → 为什么接着做？有了第一个用户进程，才谈得上"复制它"。`dup_mmap` 按 VMA 复制、`copy_range` 按页复制内容并建立带 `PTE_U` 的新映射，子进程由此拥有独立地址空间。

6. **补上退出、等待、让出与终止。**
   → 为什么最后做？这些是生命周期的收尾动作，依赖前面的地址空间回收能力（`exit_mmap`/`put_pgdir`）与调度机制。而且它们必须与 `do_wait` 的状态机一致，晚一点做、和 `do_wait` 一起调，反而更容易对齐。

7. **验证。** `make grade` 依次运行 13 个用户程序，从"最简单的 hello"到"fork + wait + kill 的组合"；三个注入测试分别覆盖进程创建、系统调用与进程控制三条主线。
   → 为什么这样安排？失败点自然收敛：用户程序起不来就是第 4 步的问题，`fork` 出错就是第 5 步，`exit/spin/forktest` 出错就是第 6 步。

---

## 四、实验内容与实现

### 前置：补回 lab2 / lab3 / lab4 的代码

**负责人：** 2413628-黄乐仁、2410868-孙锘梵

本实验代码里有八处标注了 lab2/lab3/lab4 的空缺，需要把此前实验的实现填回：

| 位置 | 需要补回的内容 | 建议负责人 |
|---|---|---|
| `kern/mm/default_pmm.c` | lab2 的 Best-Fit 管理模块（管理器名 `default_pmm_manager`） | 孙锘梵 |
| `kern/mm/pmm.c`（`page_init` 处） | lab2 的 `page_init()` | 黄乐仁 |
| `kern/mm/pmm.c`（`page_insert/page_remove` 处） | lab4 的 `page_insert()` / `page_remove()` | 黄乐仁 |
| `kern/trap/trap.c` | lab3 的两个 handler（本实验还要按功能模块一扩展 `exception_handler`） | 黄乐仁 |
| `kern/trap/trapentry.S` | lab3 的 `RESTORE_ALL` / `__alltraps`（**本实验要求扩展为用户态/内核态双向返回**） | 黄乐仁 |
| `kern/process/proc.c` | lab4 的进程创建相关代码（`proc_init` / `proc_run` / `cpu_idle` / `copy_thread` 等） | 孙锘梵 |
| `kern/process/switch.S` | lab4 的 `switch_to` | 杨斯源 |
| `kern/schedule/sched.c` | lab4 的 `schedule` | 杨斯源 |

> **注意**：`RESTORE_ALL` 不能原样照搬 lab3。lab3 的版本只适用于"纯内核、无用户态"的系统；本实验要求它支持用户态/内核态双向异常返回（用户态的 `sp`、页表根等都要正确恢复）。

---

### 功能模块一：用户态系统调用功能

**负责人：** 2413628-黄乐仁

**需要实现/修改的函数：**

```c
void exception_handler(struct trapframe *tf);   // kern/trap/trap.c（在 lab3 基础上扩展 CAUSE_USER_ECALL）
void syscall(void);                             // kern/syscall/syscall.c
static int sys_exit/fork/wait/exec/yield/kill/getpid/putc/pgdir(uint64_t arg[]);
```

**功能说明：**

本模块负责把 lab4 的内核线程体系接到用户态，核心是一条“用户态 `ecall` → 内核处理 → `sret` 回用户态”的完整链路。

1. **入口与现场保存**：用户程序执行 `ecall` 后，硬件跳到 `__alltraps`；`SAVE_ALL` 把 32 个通用寄存器与 `sstatus` / `sepc` / `stval` / `scause` 保存成 36 个槽位的 `trapframe`。用户态进入时 `sscratch` 保存内核栈顶，`SAVE_ALL` 通过 `csrrw sp, sscratch, sp` 完成“用户栈 → 内核栈”的切换，并把用户 `sp` 写回 `trapframe.gpr.sp`。
2. **异常识别与分发**：`trap()` 按 `cause` 的正负分派到 `interrupt_handler()` 或 `exception_handler()`。`exception_handler()` 在 lab3 的 illegal-instruction / breakpoint 分支之外新增 `CAUSE_USER_ECALL`：先把 `epc` 前移 4 字节（`ecall` 是 4 字节指令，不前移会重复执行），再调用 `syscall()`。
3. **系统调用分发**：`syscall()` 从 `current->tf` 的 `a0` 取系统调用号、从 `a1~a5` 取五个参数，做边界检查（`0 < num < NUM_SYSCALLS` 且槽位非空）后经 `syscalls[]` 分发给九个 `sys_*`，返回值写回 `a0`；非法号统一返回 `-E_INVAL`。
4. **九个 `sys_*` 的语义**：`sys_exit/fork/wait/exec/yield/kill` 分别转调 `do_exit/do_fork/do_wait/do_execve/do_yield/do_kill`；`sys_getpid` 返回 `current->pid`；`sys_putc` 调 `cputchar`；`sys_pgdir` 调 `print_pgdir`。`sys_wait` 的 `code_store` 与 `sys_exec` 的 `name/binary` 都是用户指针，先用 `user_mem_check` 校验，避免用户传入非法地址把内核打崩。
5. **返回路径**：`__trapret → RESTORE_ALL → sret`。`RESTORE_ALL` 先恢复 `sstatus/sepc`，再恢复除 `zero` 外的通用寄存器，`sp` 最后恢复；若 `sstatus.SPP = 0`（返回用户态），还在恢复 `sp` 之前把 `sscratch` 置为内核栈顶 `sp + 36*REGBYTES`，保证下一次用户 trap 仍能正确换栈。这一步是 lab5 相对 lab3 的关键扩展。

**注意事项（指导书原文要点）：**

- 系统调用号放在 `a0`，参数放在 `a1`~`a5`，必须与 `user/libs/syscall.c` 的封装一致。
- `exception_handler` 识别到 `CAUSE_USER_ECALL` 后**必须把 `epc` 前移**，否则返回后重复执行同一条 `ecall`。
- `syscall()` 的分发表要做边界检查，非法编号返回 `-E_INVAL`，不能越界访问。
- 涉及用户指针的参数必须用 `user_mem_check` 校验，不能直接信任。
- `RESTORE_ALL` 要能从用户态 trapframe 正确恢复（含用户 `sp`）。

**验收标准：**

- `[Test Syscall] PASS`（进程创建测试之后由 `init_main` 开头注入）
- 各用户程序（`hello`、`badarg` 等）能正确运行并输出

**最终提示词：**

#### 提示词 0：扩展 `RESTORE_ALL` 支持用户态返回

````markdown
[PROMPT]

**任务**：修改 `code/kern/trap/trapentry.S`，补全 `RESTORE_ALL` 宏与 `__alltraps` 的函数体，并把它从 lab3 的“纯内核返回”扩展为“内核态/用户态双向返回”。

**操作要求**：必须在项目中修改实际文件；保留 `//lab3 function1` 署名，并把 `YOUR CODE` 替换为学号 2413628。不要改动 `SAVE_ALL` 的寄存器布局、`forkrets` 和 `__trapret` 的入口约定；`trapframe` 固定为 36 个 8 字节槽位。

**输出要求**：直接进行文件操作，使用下面的 `[RELY]` / `[GUARANTEE]` / `[SPECIFICATION]`，不要引入与本任务无关的改动。

[RELY]

```c
// kern/trap/trapentry.S 已有的 SAVE_ALL（用户态/内核态都能进入）
csrrw sp, sscratch, sp      // 用户态进入时 sscratch == 内核栈顶；内核态进入时 sscratch == 0
bnez sp, _save_context
csrr sp, sscratch
_save_context:
    addi sp, sp, -36 * REGBYTES
    ... STORE x0/x1/x3..x31, sstatus, sepc, tval, scause ...
    csrrw s0, sscratch, x0  // s0 = 用户 sp（内核态时为内核 sp），sscratch 清零

// struct trapframe { struct pushregs gpr; status; epc; tval; cause; };  // 36*REGBYTES
// REGBYTES = 8; SSTATUS_SPP = 0x100; SSTATUS_SPIE = 0x20; SSTATUS_SIE = 0x2
// __trapret: RESTORE_ALL; sret
// forkrets: move sp, a0; j __trapret   // 新进程/内核线程第一次进入
```

[GUARANTEE]

```c
// 必须完成
.macro RESTORE_ALL
    ...
.endm

__alltraps:
    SAVE_ALL
    mv a0, sp
    jal trap
```

不允许修改 `SAVE_ALL` 的槽位布局，也不允许修改 `__trapret` / `forkrets` 的标签名。

[SPECIFICATION]

**Pre-Condition**：

- 进入 `RESTORE_ALL` 时 `sp` 指向一个完整的 `trapframe`，即 `sp + 36*REGBYTES` 就是该进程的内核栈顶；
- `sstatus.SPP` 记录被中断/异常前的特权级：1 = S 态，0 = U 态；
- 内核态 trap 的 `sscratch` 在 `SAVE_ALL` 后为 0；用户态 trap 的 `sscratch` 在 `SAVE_ALL` 后同样被清零。

**Post-Condition**：

- `sstatus`、`sepc` 按 trapframe 恢复；除 `zero` 外的 31 个通用寄存器恢复，`sp` 最后恢复；
- `sret` 后回到 `sepc`，特权级由恢复后的 `SPP` 决定；
- 若返回用户态，`sscratch` 已置为内核栈顶，下一次用户 trap 的 `SAVE_ALL` 能正确换栈。

**Case 1（返回内核态，SPP=1）**：恢复 `sstatus/sepc` 与通用寄存器，`sp` 最后恢复；不修改 `sscratch`（保持 0），避免内核 trap 递归时误用用户栈。

**Case 2（返回用户态，SPP=0）**：在恢复 `sp` 之前计算 `内核栈顶 = sp + 36*REGBYTES` 并写入 `sscratch`，然后再恢复 `sp` 与其他寄存器；`sret` 后用户态继续执行。

**Requirements**：

- 先恢复 `sepc/sstatus`，再恢复通用寄存器；`x2(sp)` 必须最后恢复；
- 计算 `sscratch` 的中间值不能放在后续会被 `LOAD` 覆盖的寄存器里（例如放在 `t0`，但要在 `LOAD x5` 之前完成 `csrw`）；
- 不要照搬 lab3 的纯内核版本：lab3 不需要设置 `sscratch`，而本实验一旦把 `SPP` 清 0，就必须补上这一步。
````

#### 提示词 1：实现 `syscall()` 与九个 `sys_*`

````markdown
[PROMPT]

**任务**：实现 `code/kern/syscall/syscall.c` 的 `syscall()` 与九个 `sys_*`，并在 `code/kern/trap/trap.c` 的 `exception_handler()` 中增加 `CAUSE_USER_ECALL` 分支。

**操作要求**：必须在项目中修改实际文件；保留 `//lab5 function1` 署名，把 `YOUR CODE` 替换为学号 2413628；不要改动 `syscalls[]` 的槽位，也不要改动 `user/libs/syscall.c` 的封装约定（调用号在 `a0`，参数在 `a1~a5`，返回值写回 `a0`）。

**输出要求**：直接进行文件操作，使用下面的信息，不要引入与本任务无关的功能。

[RELY]

```c
// trapframe 与用户封装（kern/trap/trap.h, user/libs/syscall.c）
struct trapframe { struct pushregs gpr; uintptr_t status, epc, tval, cause; };
// 系统调用号在 a0，参数 a1~a5，返回值写回 a0；ecall 是 4 字节指令
// user/libs/syscall.c 的 syscall() 已经把 num/a[0..4] 放进 a0~a5

// 系统调用号（libs/unistd.h）
SYS_exit=1, SYS_fork=2, SYS_wait=3, SYS_exec=4,
SYS_yield=10, SYS_kill=12, SYS_getpid=18, SYS_putc=30, SYS_pgdir=31

// 内核侧可依赖的接口（kern/process/proc.h, kern/mm/vmm.h, kern/libs/stdio.h, kern/mm/pmm.h）
int do_exit(int); int do_fork(uint32_t, uintptr_t, struct trapframe *);
int do_wait(int, int *); int do_execve(const char *, size_t, unsigned char *, size_t);
int do_yield(void); int do_kill(int);
bool user_mem_check(struct mm_struct *, uintptr_t, size_t, bool);
void cputchar(int); void print_pgdir(void);
extern struct proc_struct *current;   // current->pid, current->tf, current->mm
#define E_INVAL 3

// CAUSE_USER_ECALL = 0x8（libs/riscv.h）
```

[GUARANTEE]

```c
void syscall(void);
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
void exception_handler(struct trapframe *tf);  // 增加 CAUSE_USER_ECALL 分支
```

不得修改函数签名；可以增加 `static` 辅助函数或前向声明。

[SPECIFICATION]

## syscall

**Pre-Condition**：由 `exception_handler()` 在 `current->tf` 已指向当前 trapframe 时调用；`current != NULL`。

**Post-Condition**：合法号 → 对应 `sys_*` 的返回值写入 `tf->gpr.a0`；非法号 → 写入 `-E_INVAL`。

**Case 1（合法号）**：`num > 0 && num < NUM_SYSCALLS && syscalls[num] != NULL` → `arg[0..4] = a1..a5`，`tf->gpr.a0 = syscalls[num](arg)`。

**Case 2（非法号，含 0 / 未实现槽位）**：`tf->gpr.a0 = -E_INVAL`，不访问 `syscalls[]` 的空槽。

**Requirements**：必须从 `current->tf` 取 trapframe（测试直接设置 `current->tf`）；`num = 0` 必须判非法。

## 九个 sys_*

- `sys_exit`：`return do_exit((int)arg[0]);`
- `sys_fork`：`return do_fork(0, current->tf->gpr.sp, current->tf);`（必须把父进程用户栈指针传下去，`copy_thread` 用它初始化子进程的 `sp`）
- `sys_wait`：`code_store != NULL` 时用 `user_mem_check(current->mm, code_store, sizeof(int), 1)` 校验，失败返回 `-E_INVAL`，否则 `do_wait`
- `sys_exec`：对 `name`（长度 `len`）和 `binary`（长度 `size`）分别 `user_mem_check(..., 0)`，失败 `-E_INVAL`，否则 `do_execve`
- `sys_yield`：`do_yield()`
- `sys_kill`：`do_kill((int)arg[0])`
- `sys_getpid`：`current->pid`
- `sys_putc`：`cputchar((int)arg[0]); return 0;`
- `sys_pgdir`：`print_pgdir(); return 0;`

## exception_handler 的 ecall 分支

**Case**：`tf->cause == CAUSE_USER_ECALL` → 先 `tf->epc += 4`（ecall 占 4 字节），再 `syscall()`；否则返回后会重复执行同一条 `ecall`。

**Requirements**：保留 lab3 的 illegal-instruction / breakpoint 分支；用户态异常不得让内核 panic。
````

**实现迭代过程：**

1. **先补回 lab3 的现场、再补新分支。** 开始时 `trap.c` 只剩 `print_ticks/idt_init/print_regs`，直接 `make` 会在链接 `syscall.c` 前就失败。先把 lab3 的 `interrupt_handler()` 与 `exception_handler()` 原样补回，再在 `exception_handler()` 的 `switch` 里加 `CAUSE_USER_ECALL`，避免把“补回旧代码”和“扩展新功能”混在一次修改里。
2. **`syscall()` 的边界检查是第一个踩坑点。** 最初写成 `if (num >= 0 && num < NUM_SYSCALLS)`，0 号会命中 `syscalls[0]` 的空槽；同时 `SYS_clone` 等未实现槽位也没有保护。改为 `num > 0 && ... && syscalls[num] != NULL` 后，`[Test Syscall]` 的“0 号返回 `-E_INVAL`”与“`SYS_getpid` 返回 `current->pid`”两条断言同时通过。
3. **`RESTORE_ALL` 必须处理 `sscratch`。** lab3 的版本只在内核态工作，`sp` 恢复正确但 `sscratch` 仍为 0；第一次用户态 trap 返回后，下一次用户 trap 的 `SAVE_ALL` 会把用户栈当成内核栈。最终在 `RESTORE_ALL` 里判断 `sstatus.SPP`：`SPP=0` 时先算 `内核栈顶 = sp + 36*REGBYTES` 写入 `sscratch`，再恢复 `sp`。中间值放在 `t0`，并在后续 `LOAD x5` 覆盖它之前完成 `csrw`。
4. **`sys_fork` 的第二个参数不能想当然传 0。** 按任务书的伪代码先写成 `do_fork(0, 0, current->tf)`，结果 `copy_thread()` 的“`esp == 0` 表示内核线程”分支把子进程的 `gpr.sp` 写成了内核地址，子进程第一次压栈立刻 store page fault。改为把 `current->tf->gpr.sp` 作为第二个参数后，子进程从父进程的用户栈继续执行。
5. **`print_pgdir` 的链接错误。** `pmm.h` 声明了 `void print_pgdir(void)`，lab5 骨架里却没有定义；在 `pmm.c` 补了一个 Sv39 三级页表遍历（识别 1GB/2MB 大页、合并连续 4KB 页），`sys_pgdir` 才能链接通过。
6. **联调阶段还修了跨模块的阻塞问题。** 为了真正跑通 13 个用户程序，另外修正了 lab5 骨架相对 lab4 的几处回归：`get_pte()` 的非叶子页表项误置 `PTE_U`（QEMU 8.2 会直接 page fault）、`load_icode()` 没处理非页对齐的 `p_va`（本工程 user.ld 从 `0x800020` 开始）、`copy_mm()` 没更新 `proc->pgdir`、`load_icode()` 的 `mm_count` 初值、时钟中断未置 `need_resched`（`spin` 会被饿死）、SLOB arena 增长影响 `nr_free_pages` 自检，以及 `divzero` 被 GCC 优化掉 `div`。这些修改都记在各自的代码注释里。

7. **收口阶段补修：用户态不可恢复异常会无限重试。** `make grade` 跑到 `faultread` 一类程序时，串口日志在几十秒内涨到 39 MB——`cause 13`（load page fault）落在 `exception_handler` 的 `default` 分支，只打印 trapframe 就返回，而 `epc` 没有前进，`sret` 于是再次执行同一条出错指令，形成无限异常循环。修法是在 `default` 分支判断 `trap_in_kernel(tf)`：来自用户态就调用 `do_exit(-E_PANIC)` 结束当前进程（由父进程 `do_wait` 回收），内核态的异常保持原来的兜底打印。修复后 `faultread` 从 83 万行降到 125 行，并且能正常走到 `init check memory pass.`。

---

### 功能模块二：创建加载第一个用户进程

**负责人：** 2410868-孙锘梵

**需要实现的函数：**

```c
static int init_main(void *arg);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
```

**功能说明：**

本模块负责把 lab4 的「内核线程」推进到「用户进程」：内核启动时由 `proc_init()` 创建 0 号 `idleproc`，并派生 1 号内核线程 `initproc`；`initproc` 的 `init_main()` 再派生内核线程 `user_main`，由它调用 `kernel_execve()` 把自身"改造"成用户进程，执行内嵌在内核镜像里的用户程序；所有用户进程退出后，`init_main()` 等待并回收它们，最后做一次内存自检。整条链路为：

```text
proc_init() → kernel_thread(init_main) → init_main()
           → kernel_thread(user_main) → user_main() → kernel_execve()
           → do_execve() → load_icode() → __trapret → sret
           → 用户程序 main() … exit() → do_exit() → do_wait() 回收
           → "all user-mode processes have quit." → "init check memory pass."
```

七个函数的分工与关键点（`user_main` 只负责一次 `kernel_execve()` 调用，并入 `init_main` 一行说明；`alloc_proc` / `kernel_thread` 为 lab4 补回的底层设施）：

| 函数 | 职责 | 关键点 |
|---|---|---|
| `alloc_proc()` | 分配并初始化 PCB | lab5 新增字段初值：`mm=NULL`、`tf=NULL`、`pgdir=boot_pgdir_pa`、`exit_code/wait_state=0`、`cptr=yptr=optr=NULL` |
| `kernel_thread()` | 构造内核线程入口 | 栈上 trapframe：`s0=fn`、`s1=arg`、`epc=kernel_thread_entry`、`status` 置 SPP/SPIE 清 SIE，再交 `do_fork` |
| `load_icode()` | 把 ELF 装入新地址空间 | 逐段 `mm_map` + 逐页映射（**必须带 `PTE_U`**）；建用户栈；写 satp（`PADDR(mm->pgdir)`）；填 trapframe 三要素 |
| `do_execve()` | 换掉当前进程的映像 | 先 `user_mem_check` 校验名字、**先把名字拷到栈上**，再销毁旧 `mm`，最后 `load_icode` |
| `kernel_execve()` | 完成 S 态→U 态跨越 | 不能 `return`，必须手工 `mv sp, tf` 后 `j __trapret` |
| `do_wait()` | 等待并回收子进程 | 「扫描—睡眠—重扫」循环；无子进程立即 `-E_BAD_PROC`；只回收内核栈与 PCB（`mm` 由 `do_exit` 回收） |
| `init_main()` | 第一个内核线程主函数 | 派生 `user_main`，循环 `do_wait(0, NULL)`，退出前用 `assert` 校验进程数与内存无泄漏 |

本模块的三个关键设计点：

1. **trapframe 是「内核线程 → 用户进程」的唯一通道。** `load_icode` 不改写 `proc->tf` 之外的东西，用户态的第一条指令地址、用户栈、返回后的特权级全部由 `tf->epc` / `tf->gpr.sp` / `tf->status` 决定；`kernel_execve` 只是把这个 trapframe "交给" `__trapret`。这也是本模块与部分一（`RESTORE_ALL`）的接口契约：进入 `__trapret` 时 `sp` 必须指向 trapframe。
2. **页表切换必须在陷阱返回之前完成。** `load_icode` 末尾把 satp 写成 `(SATP_MODE_SV39 << 60) | (PADDR(mm->pgdir) >> RISCV_PGSHIFT)` 并 `flush_tlb()`；如果漏掉 `PADDR`（直接写内核虚拟地址）或漏掉 `flush_tlb`，用户态取指会立刻页错误。
3. **"销毁旧地址空间"与"读取用户传入的名字"存在时序冲突。** `do_execve` 的 `name` 通常指向用户栈，若先 `mm_destroy` 再 `set_proc_name` 就会读到已释放的页；正确顺序是"校验 → 拷贝到内核栈 → 销毁 → 装入 → 命名"。

此外，`init_main()` 末尾的四条断言（`initproc->cptr/yptr/optr` 为空、`nr_process == 1`、`nr_free_pages()` 回到初值、`kallocated()` 回到初值）是本模块的"自证清白"手段：它们不检查功能是否正确，而是检查有没有泄漏——只要 `do_wait` 少回收一个 PCB、内核栈或页表页，断言就会 panic。

**注意事项（指导书原文要点）：**

- `kernel_execve` 不能只调 `do_execve`，还必须**构造返回用户态的路径**（否则只换了地址空间，没有真正进入用户态）。
- `load_icode` 要正确设置用户入口 `epc`、用户栈指针、`sstatus.SPP = 0`，否则 `sret` 回不到用户态。
- `do_execve` 必须先回收旧 `mm`（`exit_mmap` / `put_pgdir` / `mm_destroy`），再装载新程序。
- `do_wait` 要与僵尸态、`WT_CHILD`、唤醒逻辑一致，否则 `init_main` 永远等不到。

**验收标准：**

- **7 分项**（`code/tools/grade.sh:341-369` 中 `run_test` 的正则）：13 个用户程序的输出里都必须同时出现 `kernel_execve: pid = 2, name = "<prog>".` 与 `init check memory pass.`——前者证明 `user_main` 成功 exec 并进入用户态，后者证明 `init_main` 末尾四条断言全部通过（无进程、内核栈、页或 kmalloc 泄漏）。
- **3 分项**（`default_check` 的固定标记）：`[Test Process Create] PASS`（本模块主指标）、`[Test Syscall] PASS`、`[Test Process Control] PASS`，以及 lab2/lab3 的 `check_alloc_page() succeeded!`、`check_pgdir() succeeded!`、`check_boot_pgdir() succeeded!`、`check_vma_struct() succeeded!`、`check_vmm() succeeded.`、`++ setup timer interrupts`（这些同时充当回归保护）。
- 运行方式：`make grade`，末行汇总为 `Total Score`；用户态出错只能由 `[user panic]` 之类信息体现，**不能把内核 panic 出来**（`! - 'user panic at .*'`）。

**最终提示词：**

#### 提示词 0：更新 `alloc_proc()` 与 `kernel_thread()`

> 在 lab4 的基础上，为 lab5 的字段（`exit_code` / `wait_state` / 进程树指针）和用户进程创建做准备。

````markdown
[PROMPT]

**任务**：修改 `code/kern/process/proc.c`，完成两个函数：

- `alloc_proc()`：在 lab4 版本的基础上补齐 lab5 新增的进程控制块字段（地址空间、trapframe、退出码、等待状态、进程树指针）；
- `kernel_thread()`：为内核线程构造初始 trapframe，并借道 `do_fork()` 让新线程第一次被调度时从 `kernel_thread_entry` 开始执行。

这两个函数是"进程创建"的底层设施：前者决定 PCB 的初始状态，后者决定新线程的入口与特权级。修改范围仅限这两个函数。

**操作要求**：你必须在项目中修改实际文件，而不是仅展示代码。保留 lab4 已有的实现与注释，保留 `//lab4 function2`、`//lab5 function2` 等署名标记，只在对应位置补全或更新。**不要修改** `copy_thread()`、`do_fork()`（属于另一模块），也不要改动 `struct proc_struct` 的定义。

**输出要求**：直接进行文件操作。使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 提供的信息，以工程真实代码为准，不要引入与本任务无关的功能。

[RELY]

```c
// 进程结构体（kern/process/proc.h:42-61）
struct proc_struct {
    enum proc_state state; int pid; int runs; uintptr_t kstack;
    volatile bool need_resched; struct proc_struct *parent;
    struct mm_struct *mm; struct context context; struct trapframe *tf;
    uintptr_t pgdir; uint32_t flags; char name[PROC_NAME_LEN + 1];
    list_entry_t list_link; list_entry_t hash_link;
    int exit_code; uint32_t wait_state;
    struct proc_struct *cptr, *yptr, *optr;   // 子/兄弟/较年轻兄弟
};

// 状态与常量（proc.h:12-15, :36, :63）
// enum proc_state: PROC_UNINIT, PROC_SLEEPING, PROC_RUNNABLE, PROC_ZOMBIE
#define PROC_NAME_LEN 15
#define PF_EXITING 0x00000001

// 内核栈（kern/mm/memlayout.h:60-61）
#define KSTACKPAGE 2
#define KSTACKSIZE (2 * PGSIZE)

// 内核页表根（kern/mm/pmm.h:29）
extern uintptr_t boot_pgdir_pa;

// 已声明但本次不实现的接口（proc.h:82）
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
#define CLONE_VM 0x00000100      // libs/unistd.h:25

// trapframe（kern/trap/trap.h:42-49）
struct trapframe { struct pushregs gpr; uintptr_t status; uintptr_t epc; uintptr_t tval; uintptr_t cause; };
// pushregs 含 s0(x8)/s1(x9)/a0(x10)/a1(x11)

// CSR 与入口符号（libs/riscv.h:46-49, :210, :214）
#define SSTATUS_SIE  0x2
#define SSTATUS_SPIE 0x20
#define SSTATUS_SPP  0x100
read_csr(sstatus)
kernel_thread_entry   // entry.S：a0←s0=函数地址，a1←s1=参数，jalr 跳过去
forkret               // switch.S：从 context 切回 __trapret
```

[GUARANTEE]

必须实现或修改的接口：

```c
static struct proc_struct *alloc_proc(void);            // 补齐 lab5 字段
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
```

你可以根据需要添加：`static` 辅助函数、模块内部宏定义。不得修改上述签名，也不得改动 `copy_thread()` / `do_fork()` 的语义。

[SPECIFICATION]

## alloc_proc

**Pre-Condition**:

- 由 `proc_init()` 与 `kernel_thread()` 间接调用，此时物理页分配器与 `kmalloc` 已可用；
- 无需持锁（PCB 尚未挂入任何链表）。

**Post-Condition**:

- 返回一块已整体清零的 PCB；
- `state = PROC_UNINIT`、`pid = -1`、`parent = NULL`、`kstack = 0`、`runs = 0`、`need_resched = 0`；
- lab5 新增字段处于"未绑定"初值：`mm = NULL`、`tf = NULL`、`pgdir = boot_pgdir_pa`、`exit_code = 0`、`wait_state = 0`、`cptr = yptr = optr = NULL`。

**Case 1（正常）**：`kmalloc` 成功 → 对整块 PCB 清零 → 逐字段赋初值 → 返回指针。

**Case 2（内存不足）**：`kmalloc` 返回 NULL → 直接返回 NULL，不 panic、不做部分初始化。

**Requirements**:

- 不在此分配 pid：pid 由 `get_pid()` 在 PCB 入表时分配（见 `do_fork`），此处保持 `-1`；
- `pgdir` 必须存放内核页表根的**物理地址**（`boot_pgdir_pa`），因为调度时直接写入 satp。

## kernel_thread

**Pre-Condition**:

- 调用者运行在 S 态内核栈上，`fn != NULL`；
- `kernel_thread_entry`、`forkret` 两个汇编标签可用。

**Post-Condition**:

- 成功：返回子线程 pid（>0），子线程处于 `PROC_RUNNABLE`；
- 子线程首次被调度时从 `kernel_thread_entry` 开始执行，`a1 = arg`（由 entry 转入时 a0 取 s0、a1 取 s1）；
- 当前线程继续执行，返回值即子线程 pid。

**Case 1（创建成功）**：在栈上构造 trapframe 并清零 → `gpr.s0 = fn`、`gpr.s1 = arg`、`epc = kernel_thread_entry`、`status = (读 sstatus | SPP | SPIE) & ~SIE` → 调用 `do_fork(clone_flags, 0, &tf)`，把返回值原样透传。

**Case 2（do_fork 失败）**：把负错误码返回给调用者；trapframe 位于栈上，无需额外清理。

**Requirements**:

- 不能直接调用 `fn(arg)`：新线程必须经 `forkret → __trapret → kernel_thread_entry` 建立自己的上下文；
- `SPP = 1` 保证 `sret` 后仍在内核态，`SPIE = 1` 决定 `sret` 后开中断，`sret` 之前保持关中断；
- `tf` 是栈上局部变量，`do_fork` 内的 `copy_thread` 会把它拷贝进子进程的内核栈顶，因此不能传全局变量。
````

#### 提示词 1：实现 `init_main()` / `user_main()` 与 `do_execve()` / `load_icode()`

````markdown
[PROMPT]

**任务**：修改 `code/kern/process/proc.c`，实现"把 ELF 映像装入一个新的用户地址空间，并让内核线程切换到用户态执行"这一整组功能，共四个函数：

- `load_icode()`：解析内存中的 ELF 映像，为新地址空间建立代码段/数据段/用户栈映射，填好 trapframe，并切换到新页表；
- `do_execve()`：回收当前进程的旧地址空间，调用 `load_icode()` 装入新映像，并更新进程名；
- `user_main()`：内核线程入口，调用 `kernel_execve()` 执行第一个用户程序；
- `init_main()`：1 号内核线程 `initproc` 的主函数，创建 `user_main` 线程并回收所有已退出的用户进程，最后做内存自检。

四个函数构成一条完整链路（`init_main → kernel_thread(user_main) → kernel_execve → do_execve → load_icode`），必须一起交付。

**操作要求**：你必须在项目中修改实际文件，而不是仅展示代码。新函数写在 `proc.c` 末尾 `//lab5 function2 YOUR CODE` 标记处，`init_main()` 用文件前部已有的前向声明。**不要修改** `do_fork()`、`copy_mm()`、`do_exit()`（属于另一模块），也不要改动 `setup_pgdir()` / `put_pgdir()` 两个已有的 static 辅助函数。

**输出要求**：直接进行文件操作。使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 提供的信息，以工程真实代码为准，不要引入与本任务无关的功能。

[RELY]

```c
// ELF 结构（libs/elf.h）
#define ELF_MAGIC 0x464C457FU
struct elfhdr { uint32_t e_magic; uint16_t e_type, e_machine; uint32_t e_version;
                uint64_t e_entry, e_phoff, e_shoff; uint32_t e_flags;
                uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx; };
struct proghdr { uint32_t p_type, p_flags; uint64_t p_offset, p_va, p_pa, p_filesz, p_memsz, p_align; };
#define ELF_PT_LOAD 1

// 地址空间管理（kern/mm/vmm.h）
struct mm_struct *mm_create(void);
void mm_destroy(struct mm_struct *mm);
int mm_map(struct mm_struct *mm, uintptr_t addr, size_t len, uint32_t vm_flags,
           struct vma_struct **vma_store);
void exit_mmap(struct mm_struct *mm);
#define VM_READ  0x1
#define VM_WRITE 0x2
#define VM_EXEC  0x4
#define VM_STACK 0x8
// proc.c 内部已有的 static 辅助函数
static int  setup_pgdir(struct mm_struct *mm);   // proc.c:397
static void put_pgdir(struct mm_struct *mm);     // proc.c:413

// 物理页与页表（kern/mm/pmm.h, kern/mm/mmu.h）
int page_insert(pde_t *pgdir, struct Page *page, uintptr_t la, uint32_t perm);
struct Page *alloc_pages(size_t n);  void free_page(struct Page *page);
#define PADDR(kva) ...               // pmm.h:59，kva < KERNBASE 时 panic
#define KADDR(pa)  ...               // pmm.h:73  工程里没有 kva2pa 函数
extern uintptr_t boot_pgdir_pa;      // pmm.h:29
size_t nr_free_pages(void);  size_t kallocated(void);   // kmalloc.c:217
#define PTE_R 0x002   // mmu.h:74-77
#define PTE_W 0x004
#define PTE_X 0x008
#define PTE_U 0x010
#define PTE_V 0x001

// 用户地址空间布局（kern/mm/memlayout.h:63-66）
#define USERTOP     0x80000000
#define USTACKTOP   USERTOP
#define USTACKSIZE  (USTACKPAGE * PGSIZE)
#define PGSIZE 4096

// trapframe 与 CSR（kern/trap/trap.h:42-49, libs/riscv.h:46-49, :140, :203）
struct trapframe { struct pushregs gpr; uintptr_t status, epc, tval, cause; };
#define SSTATUS_SIE 0x2
#define SSTATUS_SPIE 0x20
#define SSTATUS_SPP 0x100
#define SATP_MODE_SV39 8
#define RISCV_PGSHIFT 12
void flush_tlb(void);  read_csr(sstatus)  // riscv.h

// 进程相关（kern/process/proc.h:36, :77, :85; proc.c:623-635）
#define PROC_NAME_LEN 15
char *set_proc_name(struct proc_struct *proc, const char *name);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
#define KERNEL_EXECVE(x) ...                     // 用内嵌的 _binary_obj___user_##x##_out_start 调用 kernel_execve
#define KERNEL_EXECVE2(x, xstart, xsize) ...     // 供 make grade 的 -DTEST 使用
// Makefile:255 传入 -DTEST=$* -DTESTSTART=_binary_obj___user_$*_out_start -DTESTSIZE=_binary_obj___user_$*_out_size

// 当前进程
struct proc_struct *current;   // 由 sched.c 维护，proc.c 内直接可用
```

[GUARANTEE]

必须实现或修改的接口：

```c
static int load_icode(unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static void user_main(void *arg);
static int init_main(void *arg);
```

你可以根据需要添加 `static` 辅助函数、模块内部宏定义。不得修改上述签名；`load_icode` / `user_main` / `init_main` 建议保持 `static`。

[SPECIFICATION]

## load_icode

**Pre-Condition**:

- `current->mm == NULL`（`do_execve` 已保证旧地址空间已释放）；
- `binary` 指向内核可访问的内存（用户程序经 `objcopy -S -O binary` 内嵌进内核镜像）。

**Post-Condition**:

- 成功：`current->mm` 指向新 `mm_struct`，新页表包含代码段、数据段与用户栈的映射，satp 已切到新页表，`current->pgdir` 为新页表的物理地址；
- `current->tf` 三要素就绪：`epc = e_entry`、`gpr.sp = USTACKTOP`、`status` 清 `SPP` / 置 `SPIE` / 清 `SIE`；
- 失败：所有已分配资源（页、页表、mm_struct）被回收，返回负错误码，`current->mm` 仍为 NULL，satp 保持 `boot_pgdir_pa`。

**Case 1（正常）**：校验 ELF 头 → `mm_create` + `setup_pgdir` → 遍历程序头，对 `p_type == ELF_PT_LOAD` 的段调用 `mm_map`，逐页 `alloc_pages` → 清零 → 拷贝文件内有效部分 → `page_insert(..., PTE_U|PTE_W|PTE_R|PTE_X)` → 映射用户栈并逐页填页 → 写 satp + `flush_tlb` → 填 trapframe → 返回 0。

**Case 2（ELF 非法）**：`e_magic != ELF_MAGIC`，或 `e_phoff + e_phnum * sizeof(proghdr) > size` → 走已创建 mm 的回收路径，返回 `-E_INVAL`。

**Case 3（内存不足）**：`mm_create` / `setup_pgdir` / `alloc_pages` / `page_insert` 任一失败 → 按逆序回收，返回 `-E_NO_MEM`。

**Requirements**:

- 每个用户页的 PTE 必须带 `PTE_U`，否则 U 态取指/访存会 fault；
- `p_memsz > p_filesz` 的 bss 部分必须为 0（不能残留上一进程数据）；
- satp 写入格式为 `(SATP_MODE_SV39 << 60) | (PADDR(mm->pgdir) >> RISCV_PGSHIFT)`，且必须在 `flush_tlb()` 之前完成；
- 失败路径不得留下"半成品"的 `current->mm`。

## do_execve

**Pre-Condition**:

- `current` 为当前进程；`name` 长度 `len`，`name` 可位于用户地址空间；
- `binary`/`size` 描述的 ELF 已在内核内存中。

**Post-Condition**:

- 成功：旧地址空间已释放，`current` 装入新 ELF，进程名更新为 `name`（截断到 `PROC_NAME_LEN`），`tf` 就绪，返回 0；
- 失败：旧地址空间保持不变（不得先销毁再失败），返回负错误码。

**Case 1（`current->mm == NULL`，内核线程首次 exec）**：跳过旧地址空间回收，直接 `load_icode()`。

**Case 2（有旧地址空间）**：校验 `name` 的用户内存权限 → **先把名字拷贝到本地缓冲** → 锁旧 mm、减少引用计数、把 satp 切回 `boot_pgdir_pa` → `exit_mmap` / `put_pgdir` / `mm_destroy` → `load_icode()` → `set_proc_name()`。

**Case 3（`name` 非法）**：返回 `-E_INVAL`，不修改 mm。

**Requirements**:

- **时序要求**：`name` 指针可能指向即将被销毁的用户地址空间，必须先拷贝再销毁；
- 销毁旧 mm 之前必须把 satp 切回内核页表，否则内核会继续使用已被回收的页表；
- mm 的引用计数由锁机制维护，不能绕过计数直接释放。

## user_main

**Pre-Condition**: 由 `kernel_thread()` 创建的内核线程，`arg` 未使用。

**Post-Condition**: 永不正常返回；`execve` 失败时 panic。

**Case 1（编译时定义了 `TEST`）**：调用 `KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE)`。

**Case 2（未定义 `TEST`）**：调用 `KERNEL_EXECVE(exit)`。

**Requirements**: `TEST` 宏参数必须与 Makefile 中生成的用户程序名一致；两种路径最终都要落到 `kernel_execve()`。

## init_main

**Pre-Condition**: 1 号内核线程（`initproc`），由 `proc_init()` 创建；内存管理已就绪。

**Post-Condition**: 所有用户进程退出并被回收后返回 0；返回时进程链表只剩 `idleproc`。

**Case 1（正常）**：记录 `nr_free_pages()` 与 `kallocated()` 的初值 → `kernel_thread(user_main, NULL, 0)`（pid ≤ 0 则 panic）→ 循环 `do_wait(0, NULL)` 直到返回负值 → 断言 `initproc` 无子进程、`nr_process == 1`、页数与 kmalloc 字节数回到初值 → 打印自检通过信息 → 返回 0。

**Case 2（`user_main` 创建失败）**：panic，不继续执行。

**Requirements**: 内存与进程数自检必须用 `assert` 表达（这是 lab5 的评分自检点之一），不得静默跳过。
````

#### 提示词 2：实现 `kernel_execve()` 与 `do_wait()`

````markdown
[PROMPT]

**任务**：修改 `code/kern/process/proc.c`，实现两个函数：

- `kernel_execve()`：在 S 态完成"装入新映像 + 跳到用户态"的最后一步跨越，不返回调用者；
- `do_wait()`：父进程等待并回收已退出的子进程，负责释放子进程的内核栈与 PCB。

这两个函数一头一尾：`kernel_execve()` 是进入用户态的唯一出口，`do_wait()` 是用户进程生命周期的终点。

**操作要求**：你必须在项目中修改实际文件，而不是仅展示代码。新代码写在 `proc.c` 末尾 `//lab5 function2 YOUR CODE` 标记处；**不要修改** `do_exit()`、`schedule()`、`RESTORE_ALL`（属于其他模块），也不要在 `do_wait()` 里重复回收 mm（`mm` 由子进程 `do_exit()` 中的 `exit_mmap()` 负责）。

**输出要求**：直接进行文件操作。使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 提供的信息，以工程真实代码为准，不要引入与本任务无关的功能。

[RELY]

```c
// trapframe 与陷阱返回（kern/trap/trap.h:42-49, kern/trap/trapentry.S:80）
struct trapframe { struct pushregs gpr; uintptr_t status, epc, tval, cause; };
// __trapret 是 trapentry.S 中带 .globl 的汇编标签，RESTORE_ALL 由另一模块扩展为：
// 从 sp 指向的 trapframe 恢复全部寄存器，最后恢复用户 sp 并 sret

// 错误码（libs/error.h:6, :13）
#define E_BAD_PROC 2    // 返回值取负
#define E_KILLED   9

// 状态与等待（kern/process/proc.h:12-15, :63-66）
// PROC_SLEEPING / PROC_ZOMBIE / PF_EXITING = 0x1（proc.h:12-15, :63）
#define WT_INTERRUPTED 0x80000000
#define WT_CHILD (0x00000001 | WT_INTERRUPTED)

// 进程管理与调度（proc.c 内部已有，proc.h:73-86）
struct proc_struct *find_proc(int pid);
static void unhash_proc(struct proc_struct *proc);    // proc.c:328
static void remove_links(struct proc_struct *proc);   // proc.c:244
static void put_kstack(struct proc_struct *proc);      // proc.c:389
void do_exit(int error_code);  void schedule(void);
#define le2proc(le, member) to_struct((le), struct proc_struct, member)
list_entry_t proc_list;   // 全局进程链表
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);

// 用户内存校验（vmm.h:62）
bool user_mem_check(struct mm_struct *mm, uintptr_t start, size_t len, bool write);

// 中断保护（kern/sync/sync.h）
bool local_intr_save(intr_flag_t *flag);  void local_intr_restore(intr_flag_t flag);

// 测试期望（code/tools/test_lab5.c:50-58）
// init_main 一进入就调用 do_wait(-1, NULL)，必须立即返回负值（-E_BAD_PROC），不能睡眠
```

[GUARANTEE]

必须实现或修改的接口：

```c
int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
```

你可以添加 `static` 辅助函数；不得修改上述签名，也不得让 `kernel_execve()` 以普通 `return` 回到调用者。

[SPECIFICATION]

## kernel_execve

**Pre-Condition**:

- 当前进程刚通过 `do_execve()` 成功装入新映像，`current->tf` 已就绪；
- 调用者运行在 S 态。

**Post-Condition**:

- 不返回到调用者：控制流经 `__trapret` 进入 U 态，从 `tf->epc` 开始执行，用户栈为 `tf->gpr.sp`，`sstatus` 中 `SPP = 0`、`SPIE = 1`。

**Case 1（成功）**：`do_execve(...) == 0` → 用内联汇编把 `sp` 置为 `current->tf` 并 `j __trapret`，此后不再返回。

**Case 2（`do_execve` 失败）**：把负错误码作为返回值返回（此时进程仍是内核线程，可以安全返回）。

**Requirements**:

- 不能用 `return` 回到调用者：执行流仍在 S 态，必须手工构造"从陷阱返回"的现场；
- 必须跳转到 `trapentry.S` 的 `__trapret` 标签，而不是自己另写一套恢复逻辑；
- 进入 `__trapret` 时 `sp` 必须指向待恢复的 trapframe（RESTORE_ALL 依赖该约定）。

## do_wait

**Pre-Condition**:

- 调用者为父进程，`pid >= 0`，`code_store` 可为 NULL。

**Post-Condition**:

- 成功返回 0：被等待的子进程已被回收（内核栈与 PCB 释放），其退出码写入 `*code_store`；
- 失败返回负错误码且不改变任何进程的状态。

**Case 1（`pid > 0`）**：用 `find_proc(pid)` 查找；不存在或 `parent != current` → 返回 `-E_BAD_PROC`。

**Case 2（`pid == 0`）**：遍历 `proc_list`，取任意 `parent == current` 的子进程；一个都没有 → 立即返回 `-E_BAD_PROC`（不得睡眠）。

**Case 3（找到子进程且已退出）**：把该子进程移出哈希表与进程链表（先摘链），释放其内核栈与 PCB，写入 `*code_store`，返回 0。

**Case 4（找到子进程但未退出）**：`current->state = PROC_SLEEPING`、`current->wait_state = WT_CHILD`、调用 `schedule()`；被唤醒后若 `current->flags & PF_EXITING` 则 `do_exit(-E_KILLED)`，否则**重新扫描**（子进程可能已被 kill 或已被其他路径处理）。

**Case 5（`code_store` 非空）**：写入前必须确认该用户地址可写（用 `user_mem_check` 校验）。

**Requirements**:

- 必须是"扫描—睡眠—重扫"的循环结构，不能只扫描一次；
- 回收顺序：先 `unhash_proc` / `remove_links`，再释放内核栈，最后 `kfree` PCB；
- `mm` 的回收在子进程 `do_exit()` 中完成，`do_wait()` 只负责内核栈与 PCB；
- 摘链与释放之间需要关中断保护，避免与调度器竞争。
````

**实现迭代过程：**

**第一轮：照指导书写骨架，被工程实际接口"打脸"。** 先按手册把六个函数写成草稿，随后单文件编译，暴露出三个"记忆偏差"：

- `do_wait()` 里用了 `true` / `false`，报 `error: 'true' undeclared`——本仓库 `libs/defs.h:13` 只有 `typedef long long bool;`，没有引入 `<stdbool.h>`，改为 `0` / `1`；
- 计划用 `kva2pa()` 转换页表根，实际没有这个函数，工程只提供 `PADDR()` / `KADDR()` 宏（`kern/mm/pmm.h:59, :73`），全部改用 `PADDR(mm->pgdir)`；
- 手册与工程的结构体字段名不完全一致（`elfhdr`/`proghdr` 的 `p_va`、`p_filesz`、`p_memsz` 等），以 `libs/elf.h` 为准重写解析逻辑。

**第二轮：`do_execve` 的名字指针时序缺陷。** 第一版顺序是"销毁旧 mm → `load_icode` → `set_proc_name(current, name)`"。走查时发现 `name` 来自用户栈，`exit_mmap` 之后那几页已被回收，`strlen`/`strcpy` 会读到已释放页面（在本实验中可能侥幸不崩，但 fork 之后的 exec 会踩坑）。改为先在栈上 `char local_name[PROC_NAME_LEN + 1]` 拷贝并按 `PROC_NAME_LEN` 截断，再销毁旧 mm，最后用局部缓冲命名。同时把"销毁旧 mm 前必须先切回 `boot_pgdir_pa`"补进实现——否则内核会用已被回收的页表继续执行。

**第三轮：`do_wait` 的"死等"与 `init_main` 挂死。** 第一版把"没找到子进程"也当成"继续等待"，导致 `init_main` 一开始的 `do_wait(-1, NULL)` 直接睡死。对照 `code/tools/test_lab5.c:50-58` 才发现该调用期望**立即返回负值**（此时 `initproc` 还没创建子进程）。修正是把 `do_wait` 写成状态机：`pid > 0` 查不到、或 `pid == 0` 一个子进程都没有 → 立即 `-E_BAD_PROC`；找到但未退出 → 置 `PROC_SLEEPING` + `WT_CHILD` 后 `schedule()`；被唤醒后若自身 `PF_EXITING` 则 `do_exit(-E_KILLED)`，否则**重新扫描**（子进程可能已被 kill）。这一改动同时保证了"先回收僵尸、再进入睡眠"不会漏掉竞态窗口。

---

### 功能模块三：复制用户进程

**负责人：** 2412796-杨斯源（组长）

**需要实现的函数：**

```c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);   // proc.c
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);         // proc.c
int dup_mmap(struct mm_struct *to, struct mm_struct *from);                 // vmm.c
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);  // pmm.c
```

**功能说明：**

本模块把"父进程的地址空间"变成"子进程独立的地址空间"，四层职责从粗到细：

- `do_fork()` 是总入口。它在 lab4 的流程（PCB、内核栈、首次运行上下文、进程树、PID）之上，把 `copy_mm()` 接进来；成功后子进程处于 `PROC_RUNNABLE`，立刻能被调度器看到。
- `copy_mm()` 决定"复不复制"。内核线程（`current->mm == NULL`）直接置空——这正是 lab4 的路径；用户进程则 `mm_create()` 建新 mm、`setup_pgdir()` 建独立页目录，再交给 `dup_mmap()`。
- `dup_mmap()` 按 **VMA 粒度**复制：遍历父进程的 `mmap_list`，对每个区间先在子进程里 `mm_map()` 登记同样的区间与权限，再调 `copy_range()` 把这段区间里的页真正拷过去。
- `copy_range()` 按 **页粒度**复制：逐页取父进程的 PTE，`alloc_page()` 分配新页，`memcpy` 内容，再用 `page_insert()` 在子进程页表里建立映射（权限沿用源页，含 `PTE_U`）。

一句话概括：**`do_fork` 管"造人"，`copy_mm` 管"要不要给地址空间"，`dup_mmap` 管"哪些区间"，`copy_range` 管"每页怎么拷"。**

**注意事项（指导书原文要点）：**

- 普通 fork 要复制用户地址空间；内核线程路径（`current->mm == NULL`）不能去复制。
- `dup_mmap` 按 VMA 复制，保持区间顺序与权限；`copy_range` 按页复制内容并建立新映射。
- 页复制要用 `page_insert(..., PTE_U | ...)`，权限与源页一致；注意引用计数。
- `do_fork` 里 PCB、内核栈、trapframe、进程树、PID 都要正确建立，失败要回滚。

**验收标准：**

- `badarg` / `exit` / `forktest` 等用到 `fork` 的用户程序通过

**最终提示词：**

定稿原文如下，全文同时收录于 [`report/prompt.md`](./prompt.md) 第三节「提示词 0」。

````markdown
[PROMPT]
**任务**：修改 `code/kern/mm/vmm.c`、`code/kern/mm/pmm.c`、`code/kern/process/proc.c`，实现"复制用户进程"的四层函数：`do_fork()`、`copy_mm()`、`dup_mmap()`、`copy_range()`，并把 `YOUR CODE` 替换为我的学号 `2412796`。

**操作要求**：只填各自的 `//lab5 function3` 标记处；不要修改 `alloc_proc()` / `kernel_thread()`（功能模块二）、`do_exit()` / `do_yield()` / `do_kill()`（功能模块四），也不要改动 `setup_pgdir()` / `put_pgdir()` / `mm_map()` 等已有函数；编译在 `-Wall` 下无警告。

**输出要求**：使用下方信息，以工程真实定义为准，不引入与本任务无关的功能。

[RELY]
```c
// kern/mm/vmm.h
struct vma_struct { struct mm_struct *vm_mm; uintptr_t vm_start, vm_end;
                    uint32_t vm_flags; list_entry_t list_link; };
struct mm_struct { list_entry_t mmap_list; struct vma_struct *mmap_cache;
                   pde_t *pgdir; int map_count; void *sm_priv;
                   int mm_count; lock_t mm_lock; };
struct mm_struct *mm_create(void);
int  mm_map(struct mm_struct *, uintptr_t addr, size_t len, uint32_t vm_flags,
            struct vma_struct **vma_store);
void exit_mmap(struct mm_struct *mm);
void mm_destroy(struct mm_struct *mm);
int  dup_mmap(struct mm_struct *to, struct mm_struct *from);
static inline void lock_mm(struct mm_struct *mm);      // mm 为 NULL 时安全
static inline void unlock_mm(struct mm_struct *mm);
static inline int  mm_count_inc/dec(struct mm_struct *mm);

// kern/mm/pmm.h
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
pte_t *get_pte(pde_t *pgdir, uintptr_t la, bool create);
int page_insert(pde_t *pgdir, struct Page *page, uintptr_t la, uint32_t perm);
struct Page *alloc_page(void);  void free_page(struct Page *p);
void *page2kva(struct Page *p);  struct Page *pte2page(pte_t pte);
extern uintptr_t boot_pgdir_pa;
#define PTE_U 0x010
#define PTE_USER (PTE_R | PTE_W | PTE_X | PTE_U | PTE_V)
#define USER_ACCESS(start, end)   // 用户地址范围检查

// kern/process/proc.c 内已有
static int setup_pgdir(struct mm_struct *mm);
static void put_pgdir(struct mm_struct *mm);
static void copy_thread(struct proc_struct *, uintptr_t esp, struct trapframe *);
static void set_links(struct proc_struct *proc);   // 入 proc_list + 进程树，内部已 nr_process++
static int  get_pid(void);  static void hash_proc(struct proc_struct *);
void wakeup_proc(struct proc_struct *proc);
extern struct proc_struct *current, *idleproc;
#define SATP_MODE_SV39 8；RISCV_PGSHIFT 12；write_csr(satp, ...)；flush_tlb()
```

[GUARANTEE]
```c
static int  copy_mm(uint32_t clone_flags, struct proc_struct *proc);
int         do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
int         dup_mmap(struct mm_struct *to, struct mm_struct *from);
int         copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
```

[SPECIFICATION]
## copy_range
**Pre-Condition**：`start`/`end` 页对齐且在用户地址空间内。
**Post-Condition**：该区间内父进程每一个有效映射的页，都在 `to` 中有一份**内容相同、权限相同**的独立副本；返回 0。
**Case 1**（该地址在 from 中无页表项/无映射）：跳过，继续下一页。
**Case 2**（有效映射）：`alloc_page()` → `memcpy` 一页 → `page_insert(to, npage, start, perm)`。
**Requirements**：
- 必须真正复制内容（`memcpy`），不能只复制映射，否则父子共享物理页。
- 用 `page_insert` 建立映射，不要手写 PTE：引用计数与 TLB 失效由它负责。
- 分配失败返回 `-E_NO_MEM`。

## dup_mmap
**Pre-Condition**：`to` 是新建的空 mm，`from` 是父进程的 mm。
**Post-Condition**：`to` 拥有与 `from` 相同的一组 VMA，且每个 VMA 内的页都已复制；返回 0。
**Requirements**：先 `mm_map` 建区间、再 `copy_range` 拷页；任一区间失败立即返回错误码，由 `copy_mm` 统一回滚。

## copy_mm
**Pre-Condition**：`current` 是父进程。
**Post-Condition**：内核线程（`current->mm == NULL`）→ `proc->mm = NULL`，返回 0；用户进程 → `proc->mm` 指向一份全新的、内容等价于父进程的 mm，返回 0。
**Case 1**（内核线程）：直接返回 0。
**Case 2**（用户进程）：`mm_create` → `setup_pgdir` → 加锁 `dup_mmap` → `mm_count_inc`。
**Requirements**：失败按"反序回滚"：`exit_mmap` → `put_pgdir` → `mm_destroy`；`dup_mmap` 期间对父进程 mm 加锁。

## do_fork
**Pre-Condition**：`nr_process < MAX_PROCESS`。
**Post-Condition**：子进程 PCB、内核栈、地址空间、首次运行上下文全部就绪；已挂入 `proc_list` 与父进程的子进程链；状态 `PROC_RUNNABLE`；返回子进程 pid。
**Case 1**（`nr_process` 超限）：返回 `-E_NO_FREE_PROC`。
**Case 2**（alloc_proc / setup_kstack / copy_mm 失败）：逐级回滚（`kfree` / `put_kstack`），返回对应错误码。
**Requirements**：
- `get_pid` + `hash_proc` + `set_links` 必须在关中断的临界区内完成。
- 用 `set_links` 而不是 `list_add`，它同时维护父子/兄弟链与 `nr_process`。
- 最后 `wakeup_proc` 让子进程变成 `PROC_RUNNABLE`。
````

**实现迭代过程：**

**一、提示词的两轮调整**

*第一轮：只说"实现 fork 和 copy_range"。* 问题在于"复制地址空间"这件事有三层粒度（进程 → VMA → 页），只给函数名，AI 很容易把三层揉在一起写成一个函数，或者漏掉 `mm_map` 这一步——结果是子进程有页映射却没有 VMA 描述，`exit_mmap` 释放时找不到区间，内存泄漏。

*第二轮：把"三层分工"写进 `[GUARANTEE]` 与 `[SPECIFICATION]`。* 明确每个函数只负责一层：`do_fork` 造人、`copy_mm` 决定复不复制、`dup_mmap` 按区间、`copy_range` 按页；并在 `Requirements` 里写死"必须先 `mm_map` 再 `copy_range`""必须用 `page_insert` 而不是手写 PTE"。这一版生成结果一次编译通过。

**二、实现过程中处理的问题**

1. **`page2kva` 的返回类型不能塞进 `uintptr_t`。** 第一版写成 `uintptr_t src_kva = page2kva(page);`，新版 GCC 直接报 `-Wint-conversion`（指针赋给整型）。改成 `void *` 后正常——这类"能编译过但被新编译器收紧"的地方在 lab4/lab5 反复出现。
2. **`copy_range` 的 `share` 参数在 vmm.c 里传 `false` 会编译失败。** `vmm.c` 没有引入 `stdbool` 的 `true/false` 宏，必须传 `0`（语义等价）。这说明跨文件调用时不能想当然地认为宏到处都可见。
3. **`do_exit` 里必须先切回内核页表再回收用户地址空间。** 如果先 `exit_mmap` 再切 `satp`，回收过程中访问的页可能已经被释放，或者仍在用户页表映射下；顺序反了会随机崩。
4. **`do_yield` 的语义是"只置标记"而不是"立刻切换"。** 测试直接断言 `do_yield() == 0 && current->need_resched`，如果顺手在里面调 `schedule()`，`need_resched` 会被 `schedule` 清 0，断言失败。
5. **`do_kill` 只能唤醒睡眠中的进程。** `wakeup_proc()` 对 `PROC_RUNNABLE` 的进程只会 `warn`，但真正的问题是：对一个正在运行的进程"唤醒"没有意义，还可能打乱它的状态；所以只在 `PROC_SLEEPING` 时调用。

---

### 功能模块四：其余系统调用

**负责人：** 2412796-杨斯源（组长）

**需要实现的函数：**

```c
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
```

**功能说明：**

本模块是进程生命周期的"收尾"部分，三个函数分别对应三种结束方式：

- `do_exit()` 是**主动结束**。它先把页表切回内核页表、回收用户地址空间（最后一个使用者才真正 `exit_mmap`/`put_pgdir`/`mm_destroy`），再把进程置为 `PROC_ZOMBIE`、记录 `exit_code`、唤醒等待中的父进程，最后 `schedule()` 让出 CPU 永不再返回。内核栈不在这里释放——由父进程 `do_wait` 回收，因为退出后内核还要靠这块栈完成切换。
- `do_yield()` 是**主动让出**。只把 `current->need_resched` 置 1 就返回，具体切给谁由 `schedule()` 决定；这样"让出的意愿"和"调度的决策"被分开，也避免了在系统调用返回路径里嵌套调度。
- `do_kill()` 是**被动终止**。找到目标进程，置 `PF_EXITING`；若它正在睡眠则唤醒，让它在下一个检查点自行退出。它只"通知"，不强制释放资源——资源仍由 `do_exit` 那条路径统一回收。

**注意事项（指导书原文要点）：**

- `do_exit` 不能让 `idleproc` / `initproc` 退出；要先释放用户地址空间，再置 `PROC_ZOMBIE` 并唤醒父进程。
- 退出、等待、僵尸回收三者必须状态机一致，否则出现僵尸无人回收或父进程永久睡眠。
- `do_yield` 置 `need_resched` 后交给调度器；`do_kill` 修改目标状态并视情况唤醒。
- 状态转换要在临界区内完成，不能留半更新状态。

**验收标准：**

- `[Test Process Control] PASS`
- `exit` / `spin`（kill 子进程）/ `yield` 等用户程序通过

**最终提示词：**

定稿原文如下，全文同时收录于 [`report/prompt.md`](./prompt.md) 第三节「提示词 1」。

````markdown
[PROMPT]
**任务**：修改 `code/kern/process/proc.c`，在 `//lab5 function4` 标记处实现 `do_exit()`、`do_yield()`、`do_kill()`，并把 `YOUR CODE` 替换为我的学号 `2412796`。

**操作要求**：只改这三个函数；不要修改 `do_fork()` / `copy_mm()`（功能模块三）、`do_wait()`（功能模块二）以及 `put_pgdir()` 等已有辅助函数；编译在 `-Wall` 下无警告。

**输出要求**：使用下方信息，以工程真实定义为准。

[RELY]
```c
// kern/process/proc.h
struct proc_struct { ... enum proc_state state; int pid; int exit_code;
                     uint32_t wait_state, flags; struct mm_struct *mm;
                     struct proc_struct *parent, *cptr, *yptr, *optr; ... };
#define PROC_UNINIT / PROC_SLEEPING / PROC_RUNNABLE / PROC_ZOMBIE
#define PF_EXITING   0x00000001
#define WT_CHILD     (0x00000001 | WT_INTERRUPTED)
struct proc_struct *find_proc(int pid);
void wakeup_proc(struct proc_struct *proc);   // 对 ZOMBIE 断言失败
void schedule(void);
extern struct proc_struct *current, *idleproc, *initproc;
static void put_pgdir(struct mm_struct *mm);  // proc.c 内已有

// kern/mm/vmm.h
void exit_mmap(struct mm_struct *mm);         // 断言 mm_count == 0
void mm_destroy(struct mm_struct *mm);
static inline void lock_mm/unlock_mm(struct mm_struct *mm);
static inline int mm_count_dec(struct mm_struct *mm);

// kern/mm/pmm.h、libs/riscv.h
extern uintptr_t boot_pgdir_pa;
#define SATP_MODE_SV39 8；RISCV_PGSHIFT 12
write_csr(satp, ...)；flush_tlb()
local_intr_save(flag) / local_intr_restore(flag)
```

[GUARANTEE]
```c
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
```

[SPECIFICATION]
## do_exit
**Pre-Condition**：`current` 不是 `idleproc` / `initproc`。
**Post-Condition**：用户地址空间已回收（最后一个使用者）；`state = PROC_ZOMBIE`；`exit_code` 已记录；父进程若在 `WT_CHILD` 等待已被唤醒；函数不再返回。
**Case 1**（`mm != NULL`）：先把 `satp` 切回内核页表并 `flush_tlb`，再 `mm_count_dec`；减到 0 才 `exit_mmap` → `put_pgdir` → `mm_destroy`。
**Case 2**（内核线程 `mm == NULL`）：跳过地址空间回收。
**Requirements**：
- 必须先切页表、后回收，顺序反了会访问到已释放的映射。
- 不能在 `ZOMBIE` 之前释放内核栈（由父进程 `do_wait` 回收）。
- 唤醒父进程后调用 `schedule()`，并保证不会返回（末尾 `panic` 兜底）。

## do_yield
**Post-Condition**：`current->need_resched = 1`；返回 0。
**Requirements**：只置标记，不得在此调用 `schedule()`（会把标记清 0，测试断言失败）。

## do_kill
**Pre-Condition**：`pid` 任意。
**Post-Condition**：目标有效且未在退出中 → 置 `PF_EXITING`，返回 0；否则返回 `-E_INVAL`。
**Case 1**（找不到 / 已 `ZOMBIE` / `PROC_UNINIT`）：返回 `-E_INVAL`。
**Case 2**（已 `PF_EXITING`）：返回 `-E_INVAL`。
**Case 3**（睡眠中）：置标志后 `wakeup_proc` 使其去检查退出条件。
**Requirements**：只通知不回收；对 `PROC_RUNNABLE` 的进程不要调 `wakeup_proc`。
````

**实现迭代过程：**

**一、提示词的两轮调整**

*第一轮：只写了三个函数的职责。* 生成结果在 `do_exit` 里直接把 `exit_mmap` 放在切页表之前，并且顺手释放了内核栈。前者在"释放过程中还要访问用户页"时会崩，后者会让 `schedule()` 在已释放的栈上运行。

*第二轮：把"顺序"与"资源归属"写进 `Requirements`。* 明确"先切 `satp` 再回收""内核栈由父进程 `do_wait` 回收""`do_yield` 只置标记"，并在 `[RELY]` 里注明 `exit_mmap` 断言 `mm_count == 0`——这直接决定了必须先 `mm_count_dec` 再回收。

**二、实现过程中处理的问题**

1. **`exit_mmap` 的断言要求先减计数。** 它的第一行是 `assert(mm_count(mm) == 0)`，所以 `do_exit` 必须先 `mm_count_dec`，减到 0 再调用；如果顺序反了，内核直接断言失败。
2. **`do_yield` 不能"顺便调度"。** 测试断言 `do_yield() == 0 && current->need_resched`，而在 `schedule()` 开头就会把 `need_resched` 清 0——所以让出动作必须留给调用者的返回路径。
3. **`do_kill` 对运行态进程调 `wakeup_proc` 只会打 warning。** `wakeup_proc` 内部对 `PROC_RUNNABLE` 走 `warn` 分支，虽然不致命，但语义上"唤醒一个正在运行的进程"是错的；改成只在 `PROC_SLEEPING` 时调用。
4. **`do_kill(-1)` 必须返回 `-E_INVAL`。** `find_proc()` 对非法 pid 返回 `NULL`，所以判断要写成"找不到或状态非法都返回 `-E_INVAL`"，这正是 `[Test Process Control]` 的断言。

---

### 扩展练习（Challenge）

**1. 该用户程序是何时被预先加载到内存中的？与常用操作系统的加载有何区别，原因是什么？**

**答：在编译链接阶段就被放进了内核镜像，内核启动时随镜像一起进入内存。**

具体链路：

1. `Makefile` 把 `user/` 下的每个程序编译成 ELF，再用 `objcopy -O binary` 转成纯二进制；
2. 链接内核时用 `ld --format=binary` 把这些二进制**直接塞进内核镜像**，同时生成全局符号 `_binary_obj___user_<名字>_out_start` 与 `..._size`；
3. QEMU 加载 `ucore.img` 时，这些二进制就和其他内核数据一样位于物理内存中；
4. `kernel_execve()` 通过 `KERNEL_EXECVE(x)` 宏拿到上述符号，把"内存里的起始地址 + 大小"交给 `do_execve → load_icode`，由后者解析 ELF 并建立**新的用户地址空间**。

**与常用操作系统的区别**：

| | 常用 OS | 本实验的 ucore |
|---|---|---|
| 程序存放在哪 | 磁盘上的文件系统 | 内核镜像的 `.data` 段里 |
| 何时进入内存 | 执行时由加载器从磁盘读入 | 内核启动时就已全部在内存中 |
| 装载方式 | 文件系统 + 按需分页 | `memcpy` 式地把二进制拷进新分配的页 |
| 换页/置换 | 支持 | 不支持 |

**原因**：本实验的 ucore 还没有文件系统和磁盘驱动（那是 lab8 的内容），也没有按需分页（lab9）。为了把注意力集中在"进程管理 + 系统调用 + 地址空间"上，把用户程序直接编进内核镜像是最省事、最容易复现的做法。代价是内核镜像会随用户程序变多而变大，且程序无法在运行时动态更换。

**2. 写时复制（COW）——本次未实现**

本组没有实现 COW（属 big challenge），这里只说明如果要做，思路与状态转换：

- **fork 时**：`copy_range(..., share = true)` 不再拷贝内容，而是父子共享同一物理页，`ref++`，并**清除 PTE 的 W 位**（改成只读）；双方 VMA 仍标记为可写，由页表权限兜底。
- **写入时**：CPU 因 W 位为 0 触发 `CAUSE_STORE_PAGE_FAULT`；`do_pgfault` 检查该页是否处于"共享"状态（`ref > 1`）：
  - 是 → `alloc_page` + `memcpy` 复制内容 → 修改当前进程 PTE 指向新页、恢复 W 位、旧页 `ref--`；
  - 否（`ref == 1`）→ 说明只剩自己，直接把 PTE 改回可写即可。
- **状态转换**：`共享只读（ref≥2）` --写--> `私有可写（ref=1）`；最后一次 `exit_mmap` 时 `ref` 归零，页面被释放。
- **要点**：刷新 TLB（PTE 权限变了）、`ref` 计数与页表权限必须同步、`fork` 与 `page fault` 两条路径对同一页的并发访问要在临界区内。

> 参考 dirtycow 漏洞的成因：内核在 COW 路径上对"只读映射"的写权限处理不当，导致本应复制页面的写操作直接改到了共享页上，从而篡改只读的敏感文件。这正说明 COW 的关键在于"权限位与引用计数必须严格一致"。

---

## 五、测试与验证

### 5.1 编译与运行（`make qemu`）

`make` 编译通过（`-Wall`，无警告）。默认运行 `exit` 程序，启动过程按顺序可以观察到：

1. **内核自检**：`memory management: default_pmm_manager` → `check_alloc_page()` / `check_pgdir()` / `check_boot_pgdir()` → `use SLOB allocator` → `check_vma_struct()` / `check_vmm()` → `++ setup timer interrupts`，说明 lab2~lab4 补回的代码与 lab5 的页表、地址空间都正常。
2. **第一次进入用户态**：`kernel_execve: pid = 2, name = "exit".` 表示 `user_main` 已经通过 `kernel_execve` 把内嵌的 `exit` 程序装入并切到 U 态。
3. **用户程序运行**：

```
I am the parent. Forking the child...
I am parent, fork a child pid 3
I am the parent, waiting now..
I am the child.
waitpid 3 ok.
exit pass.
all user-mode processes have quit.
init check memory pass.
```

这几行同时验证了 `fork`（产生 pid 3）、`wait`（父进程等待子进程）、`exit`（子进程退出）三条系统调用链路。

> **关于末尾的 `kernel panic ... initproc exit.`**：`init_main()` 在确认所有用户进程退出、内存自检通过后返回，`kernel_thread_entry` 于是调用 `do_exit()`；本实验规定 `initproc` 不允许退出（`do_exit` 里 `panic("initproc exit.")`），所以这条 panic 是**预期行为**——它出现在所有测试输出之后，不影响任何判定。

![make qemu 运行结果](./images/lab5_qemu.png)

### 5.2 自动评分（`make grade`）

`tools/grade.sh` 会依次构建并运行 13 个用户程序，每个程序检查内核自检输出与测试标记：

| 程序 | 检查要点 |
|---|---|
| `badsegment` / `divzero` / `softint` | 段错误、除零、软件中断异常处理 |
| `faultread` / `faultreadkernel` | 非法读不得 panic |
| `hello` / `testbss` / `pgdir` | 基本用户态运行、bss 清零、页表打印 |
| `yield` / `badarg` | 让出 CPU、非法参数返回错误 |
| `exit` / `spin` / `forktest` | 退出与等待、kill、fork 压力测试 |

**实测结果：`Total Score: 130/130`，13 个程序全部通过。**

| 程序 | 结果 | 程序 | 结果 |
|---|---|---|---|
| `badsegment` | OK | `hello` | OK |
| `divzero` | OK | `testbss` | OK |
| `softint` | OK | `pgdir` | OK |
| `faultread` | OK | `yield` | OK |
| `faultreadkernel` | OK | `badarg` | OK |
| `exit` | OK | `spin` | OK |
| `forktest` | OK | | |

三个注入测试（`[Test Process Create]` / `[Test Syscall]` / `[Test Process Control]`）也全部出现在内核输出中，说明进程创建、系统调用分发、进程控制三条主线都正确。

> 说明：本组把 `grade.sh` 原先的 GDB 断点机制改成了"轮询串口输出、连续 3 秒不增长才收尾"（原断点地址的推导方式在 riscv64 上不可用）。早期版本中 `faultread` / `faultreadkernel` / `testbss` 三个程序各要 90 秒——因为用户态的页错误被 `exception_handler` 的兜底分支反复打印形成死循环；收口阶段改为"用户态不可恢复异常直接 `do_exit`"后，13 个程序都在 5～8 秒内结束（见功能模块一的第 7 条）。

![make grade 评分结果](./images/lab5_grade.png)

### 5.3 GDB 调试：用户态 `ecall` → 内核处理 → `sret` 全链路

**调试：2413628-黄乐仁**

自动评分只能说明“结果对了”，不能说明“路径对了”。为了确认部分一实现的系统调用链路确实经过 `ecall → __alltraps → exception_handler → syscall → __trapret → sret`，本节用双 GDB 对一次用户态 `putc` 系统调用做了全程跟踪：客户机 GDB 看 ucore 的虚拟地址与寄存器，宿主机 GDB attach 到 QEMU 进程、看 QEMU 如何解释这条 `ecall`。

> 说明：本节的双 GDB 调试在 Ubuntu 22.04 的源码构建 QEMU 8.2.2（`--enable-debug`）上完成——apt 版 QEMU 已剥离符号，只能看到地址，无法按 `riscv_cpu_do_interrupt` 等函数名下断点。其余 `make qemu` / `make grade` 测试使用环境表中的 Ubuntu 24.04 + apt QEMU。
>
> 本节所有图片均为该环境下实际运行的 xterm 终端窗口截图（三个 tmux 窗口分别对应终端 1/2/3），由 ImageMagick `import` 直接抓取窗口内容，未做重绘、拼接或手工改写。图中主机名为 WSL2 的 `DESKTOP-R9J5KBR`，宿主机栈帧中的 `clone3.S`/`pthread_create.c` 等路径也来自 WSL2 的 Ubuntu 22.04。
>
> 本节调试所用内核由 Ubuntu 22.04 的 apt 交叉工具链编译：`riscv64-unknown-elf-gcc () 10.2.0`（包 `gcc-riscv64-unknown-elf 10.2.0-0ubuntu1`，binutils 2.35.1）。该 `bin/kernel` 中 `__alltraps = 0xffffffffc0200dd4`、`__trapret = 0xffffffffc0200e44`，`sret` 在 `__trapret+0x5a = 0xffffffffc0200e9e`。**换用其他交叉编译器时符号地址会整体偏移**：例如环境表中的 `riscv64-unknown-elf-gcc 15.1.0` 构建出的 `__alltraps = 0xffffffffc0200d10`、`__trapret = 0xffffffffc0200d80`（相差 0xc4），这是代码生成差异而非源码差异。复现时请以自己 `bin/kernel` 的 `riscv64-unknown-elf-nm` 输出和反汇编得到的 `sret` 地址为准；本节重点在于 `cause=8`、`epc 0x800104 → 0x800108`、`priv 1 → 0` 等与地址无关的语义。

**（1）三个终端的分工**

| 终端 | 角色 | 启动方式 | 可见符号 |
|---|---|---|---|
| 终端 1 | 调试版 QEMU | `make QEMU=/root/qemu-8.2.2/build/qemu-system-riscv64 debug` | `-s -S` 在第一条指令前暂停，监听 1234 端口 |
| 终端 2 | 宿主机 GDB | `gdb -p $(pgrep -f 'qemu-system-riscv64 -machine virt')` | QEMU 源码符号：`helper_raise_exception` / `riscv_cpu_do_interrupt` / `helper_sret` |
| 终端 3 | 客户机 GDB | `make gdb` | ucore 内核与用户程序的 RISC-V 符号 |

终端 2 attach 的是 **QEMU 进程本身**（x86_64 代码），所以能看到 `helper_*`、`riscv_cpu_do_interrupt` 等 QEMU 内部函数；终端 3 连接的是 QEMU 的 gdbstub，只能看到客户机（RISC-V）的地址空间。两者不能混用——在客户机 GDB 里设 `b helper_raise_exception` 会报 `Function "helper_raise_exception" not defined`。

宿主机 GDB 之所以能按函数名下断点，是因为 QEMU 是带调试信息编译的：

```bash
./configure --target-list=riscv64-softmmu --enable-debug
make -j$(nproc)
# 可执行文件：/root/qemu-8.2.2/build/qemu-system-riscv64
```

**（2）断点设置**

```gdb
# 终端 3：先启动内核，再加载用户程序符号
b kern_init
c
add-symbol-file obj/__user_exit.out
b *0x800104                  # user/libs/syscall.c 中 ecall 指令的地址
c

# 终端 2：等客户机停在用户态 ecall 之前再设断点，
# 避免启动阶段 OpenSBI 探测指令产生的 exception=2 把 QEMU 停住
b helper_raise_exception
condition $bpnum exception == 8 && env->priv == 0
b riscv_raise_exception
condition $bpnum exception == 8 && env->priv == 0
b riscv_cpu_do_interrupt
condition $bpnum cs->exception_index == 8 && ((RISCVCPU *)cs)->env.priv == 0
```

这里有一个 QEMU 8.2 的细节：`target/riscv/insn_trans/trans_privileged.c.inc` 中的 `trans_ecall()` 固定写的是

```c
/* always generates U-level ECALL, fixed in do_interrupt handler */
generate_exception(ctx, RISCV_EXCP_U_ECALL);
```

也就是说，**S 态和 U 态的 `ecall` 在翻译阶段都先报成 cause 8**，真正的区分发生在 `riscv_cpu_do_interrupt()` 里：它按 `env->priv` 把 cause 改写成 9（S 态）或保持 8（U 态）。因此：

- 只写 `condition exception == 8` 是不够的。内核打印字符时会通过 SBI 执行一条 S 态 `ecall`（`cons_putc` 中的 `ecall`），它同样以 `exception=8` 进入 `helper_raise_exception`，会把调试反复打断；
- 必须加 `env->priv == 0`。`riscv_cpu_do_interrupt` 入口处局部变量 `env` 还没赋值，条件里改用 `((RISCVCPU *)cs)->env.priv` 才稳定。

**（3）实测过程与观察值**

1. **用户态 ecall 之前**：客户机 GDB 停在 `0x800104`，`$a0 = 0x1e`（30，`SYS_putc`），`$a1 = 0x49`（字符 `'I'`），`$sp = 0x7ffffe50`（用户栈）。这是 `exit` 程序第一次 `cprintf` 输出的第一个字符。

   ![图 5-1 用户态 ecall 之前](./images/lab5_gdb_01_ecall.png)

2. **QEMU 侧解释 ecall**：客户机执行 `ecall` 后，宿主机 GDB 依次命中 `helper_raise_exception`、`riscv_raise_exception`、`riscv_cpu_do_interrupt`：
   - `helper_raise_exception`：`exception = 8`，`env->pc = 0x800104`，`env->priv = 0`；`bt` 显示调用者是 `code_gen_buffer → cpu_tb_exec`，说明这是 TCG 生成的代码在调用 helper。
   - `riscv_raise_exception`：同样的 `exception = 8`，调用链为 `helper_raise_exception → riscv_raise_exception`。
   - `riscv_cpu_do_interrupt`：`bt` 显示由 `cpu_handle_exception` 进入。执行完该函数后：`sepc = 0x800104`、`scause = 0x8`、`env->pc = 0xffffffffc0200dd4`、`priv = 1`、`SPP = 0`（陷入前是 U 态）、`SPIE = 1`、`SIE = 0`。`0xffffffffc0200dd4` 正是 `bin/kernel` 符号表里的 `__alltraps`，与 `stvec` 一致。

   ![图 5-2 宿主机 GDB 命中 helper_raise_exception](./images/lab5_gdb_02_helper.png)

   ![图 5-3 宿主机 GDB 观察 riscv_cpu_do_interrupt 后的 CSR 状态](./images/lab5_gdb_03_interrupt.png)

3. **内核侧处理**：客户机 GDB 在 `exception_handler()` 停下，`tf->cause = 0x8`、`tf->epc = 0x800104`、`tf->gpr.a0 = 0x1e`、`tf->gpr.a1 = 0x49`；继续到 `syscall()` 时，`current->tf->epc` 已经是 `0x800108`，直接验证了 `CAUSE_USER_ECALL` 分支里的 `tf->epc += 4`。`syscalls[30]` 指向 `sys_putc`；`finish` 返回后 `current->tf->gpr.a0 = 0x0`，说明 `sys_putc` 的返回值已写回用户寄存器。

   ![图 5-4 客户机 GDB 停在 exception_handler](./images/lab5_gdb_04_exception_handler.png)

   ![图 5-5 客户机 GDB 观察 syscall 分发与返回值](./images/lab5_gdb_05_syscall.png)

4. **sret 返回用户态**：客户机在 `__trapret` 的 `sret`（`0xffffffffc0200e9e`）停下，此时 `sepc = 0x800108`；宿主机 GDB 在 `helper_sret` 入口看到 `env->pc` 为 sret 地址、`env->sepc = 0x800108`、`env->priv = 1`。执行到 `helper_sret` 的 `return retpc`（`op_helper.c:316`）后，`env->priv` 变为 `0`，`sepc` 保持 `0x800108`。客户机继续运行后停在 `0x800108`，`$sp = 0x7ffffe50`，即回到用户态、回到 `ecall` 的下一条指令。

   ![图 5-6 宿主机 GDB 观察 helper_sret](./images/lab5_gdb_06_sret.png)

   ![图 5-7 sret 之后客户机回到用户态 0x800108](./images/lab5_gdb_07_back_user.png)

**（4）调试过程中遇到的三个问题**

1. **宿主机 GDB 与客户机 GDB 混淆**：最初在 `make gdb` 的窗口里设 `b helper_raise_exception`，报符号不存在。`make gdb` 连接的是 1234 端口的 gdbstub，看到的是客户机 RISC-V 代码；QEMU 的 helper 只能由 `gdb -p <QEMU_PID>` attach 宿主机进程来调试。
2. **`exception == 8` 断点被 S 态 SBI 调用误触发**：内核 `cputchar → cons_putc` 里有 `a7=1` 的 SBI `ecall`，QEMU 8.2 在 helper 层同样报 cause 8。加上 `env->priv == 0` 后，断点只在真正的用户态系统调用上命中。
3. **跨特权级 `si` 与 `finish` 的行为与直觉不同**：在 QEMU 8.2 的 gdbstub 下，对 `ecall` / `sret` 直接 `si` 不一定会停在异常向量或下一条用户指令，可能一直跑到下一个断点；对 `helper_sret` 用 `finish` 也可能因 JIT 返回地址而落到 `cpu_exec_setjmp`。最终改用“显式断点定位每个阶段”的方式：内核侧用 `exception_handler`、`syscall`、`0x800108`，QEMU 侧用 helper/中断入口断点，`helper_sret` 内部用 `until 316` 走到 `return retpc` 再读 `env->priv`。

**（5）结论**

这次调试把部分一的每条设计都落到了可观测的值上：

| 观察点 | 实测值 | 对应实现 |
|---|---|---|
| 用户态系统调用号/参数 | `a0=30`、`a1=0x49` | `user/libs/syscall.c` 的封装约定 |
| 异常号 | `scause=0x8`、`tf->cause=0x8` | `CAUSE_USER_ECALL` 分支 |
| 返回地址前移 | `epc: 0x800104 → 0x800108` | `exception_handler` 中 `tf->epc += 4` |
| 分发表 | `syscalls[30] = sys_putc` | `syscall()` 的边界检查与分发 |
| 返回值写回 | `tf->gpr.a0 = 0` | `tf->gpr.a0 = syscalls[num](arg)` |
| 陷入时的特权级 | `priv=1`、`SPP=0`、`SIE=0`、`SPIE=1` | 硬件/`riscv_cpu_do_interrupt` 的现场保存 |
| 返回用户态 | `sepc=0x800108`、`priv: 1→0`、用户 `sp=0x7ffffe50` | `RESTORE_ALL` 的 `SPP=0` 分支 + `sret` |

---

## 六、实验总结与收获

### 对操作系统的理解

**1. 本实验中重要的知识点，及与 OS 原理中对应知识点的关系**

| 本实验中的知识点 | 对应 OS 原理中的知识点 | 含义、关系与差异 |
|---|---|---|
| U 态与 S 态的切换、`sstatus.SPP` | 用户态 / 内核态、特权级 | 原理讲特权级隔离；本实验用 `SPP=0` 表示返回到 U 态、`SPP=1` 表示内核态。**差异**：本实验没有 TSS，栈的切换靠 `sscratch`。 |
| `ecall` 与系统调用号 | 系统调用机制（`int 0x80` / `syscall` 指令） | 原理讲用户通过陷入请求服务；本实验 `ecall` 触发 `CAUSE_USER_ECALL`，号在 `a0`、参数在 `a1~a5`。**关系**：完全对应，只是指令与寄存器不同。 |
| `trapframe` + `sret` 的返回路径 | 中断返回、上下文恢复 | 原理讲"恢复现场后返回"；本实验的返回地址来自 `sepc`，特权级来自 `sstatus.SPP`。**差异**：lab5 的 `RESTORE_ALL` 还要维护 `sscratch`，否则第二次用户 Trap 会写错栈。 |
| ELF 装载与 `mm_map` / `page_insert` | 程序加载、地址空间布局 | 原理讲可执行文件如何映射进地址空间；本实验手工解析 `proghdr`、建 VMA、逐段映射。**差异**：没有文件系统与按需分页，程序是编译期嵌进镜像的。 |
| `mm_struct` / `vma_struct` | 进程地址空间描述（Linux 的 `mm_struct` / `vm_area_struct`） | 本实验结构与 Linux 同名同义，是它的最小子集：没有反向映射、没有页表锁。 |
| `fork` 的地址空间复制 | 写时复制（COW） | 原理讲 COW 以省内存；本实验是**真复制**（`copy_range` 逐页 `memcpy`）。**差异**：实现简单但代价高，COW 作为 challenge 未做。 |
| 进程树与僵尸态 | 父子进程、`wait`/`exit`、僵尸 | 原理讲父进程回收子进程；本实验用 `cptr/yptr/optr` 维护进程树，`do_exit` 置 `PROC_ZOMBIE`，`do_wait` 回收。**关系**：对应得很完整。 |
| `do_yield` 与 `need_resched` | 调度点、主动让出 | 原理讲时间片与让出；本实验的调度点只有显式置位 `need_resched` 这一处，没有时钟抢占。 |

**2. OS 原理中很重要、但本实验没有对应上的知识点**

1. **按需分页与缺页异常处理**：用户页在 `load_icode` 时一次性映射完，`do_pgfault` 只在越界访问时触发，不负责"按需分配"；没有写时复制。
2. **页面置换与换页**：物理内存固定 128 MB，只分配不换出；没有 swap、没有 LRU 之类的置换算法。
3. **文件系统与动态加载**：用户程序编译期嵌入内核镜像，没有 `open/read`，也没有动态链接与共享库。
4. **抢占式调度**：没有时间片、没有时钟驱动的调度点，`do_yield` 是主动让出的唯一途径。
5. **多核（SMP）与并发**：单 Hart，临界区靠关中断；没有自旋锁、没有 TLB shootdown、没有核间中断。
6. **线程库与用户态线程**：只有内核线程与进程，没有 pthread 一类的用户态线程模型。
7. **信号、IPC 与文件描述符**：没有 `kill` 之外的异步通知机制，进程之间无法通信；PCB 里也没有 fd 表。
8. **内存保护的高级形式**：只有 PTE 的 R/W/X/U 位，没有 NX 之外的更多保护（如 SMEP/SMAP），也没有 ASLR。

### AI 协作开发的经验

**1. "分层"必须写进提示词，否则 AI 会把三层揉成一个函数。**

`fork` 的地址空间复制有"进程 → VMA → 页"三层，第一版提示词只列了函数名，生成结果把 `mm_map` 和 `copy_range` 混在一起写，子进程有页映射却没有 VMA 描述，`exit_mmap` 遍历时找不到区间。把"每个函数只负责一层"写成硬约束后，生成结果的结构立刻就对了。

**2. 顺序类约束要写成 `Requirements`，不能只放在说明里。**

`do_exit` 里"先切 `satp` 再 `exit_mmap`"、`RESTORE_ALL` 里"`sscratch` 必须在返回用户态前重设"——这些都是**顺序错了就随机崩**的约束，写进 `Requirements` 才真正约束生成结果。

**3. 新工具链会收紧旧代码的写法。**

`page2kva()` 返回 `void *`，赋给 `uintptr_t` 在新版 GCC 下是错误；`vmm.c` 里没有 `stdbool` 的 `false`。这类问题不是逻辑错误，但会让整棵树编不过，而且报错信息指向的是"框架代码"而不是"你的改动"——遇到时要先怀疑工具链差异。

**4. 最硬的规格是测试断言。**

`do_yield()` 必须返回 0 且置 `need_resched`、`do_kill(-1)` 必须返回 `-E_INVAL`、`ecall` 后 `epc` 必须等于 `0x1004`——这些断言比任何文字描述都精确。设计提示词时把断言抄进 `SPECIFICATION`，生成结果与验收标准就不会错位。

**5. 收口阶段：接口边界最容易出问题。**

三个人并行开发，`sys_*`（部分一）调用 `do_*`（部分二、三），边界上的语义约定必须提前说清：`sys_fork` 传的用户栈指针、`do_wait` 的 pid 语义、`do_exit` 的回收责任。合并后第一次跑 `make grade` 时，"谁该回收内核栈""谁负责切页表"这类问题会以 panic 的形式集中暴露——这也是为什么收口必须由一个人统一做。

---

## 七、提交前自检

- [x] 八处 lab2/lab3/lab4 代码已补回，全部 `lab5 functionN YOUR CODE` 已填并替换为学号
- [x] `RESTORE_ALL` 已扩展为用户态/内核态双向返回
- [x] `SAVE_ALL`、`struct trapframe`、`trap()` 签名未被修改
- [x] `make` 编译通过且无警告，`make grade` 全部通过
- [x] 全文无"待填写"；每个功能模块都有「最终提示词」与「实现迭代过程」
- [x] `prompt.md` 三节齐全，迭代记录表已填
- [x] `images/` 下截图齐全且为真实截图，路径为相对路径
- [x] 成果在 `lab5` 分支，根目录只有 `code/` 与 `report/`
