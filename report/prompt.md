# Lab 5 提示词汇总

> **本文件的组织方式**
>
> 本文件按小组成员分部分汇总本实验使用过的提示词：
>
> - **部分一：用户态系统调用** —— 负责人 2413628-黄乐仁
> - **部分二：创建加载第一个用户进程** —— 负责人 2410868-孙锘梵
> - **部分三：复制用户进程 + 其余系统调用** —— 负责人 2412796-杨斯源（组长）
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
> **lab5 的特点**：本实验依赖 lab2/3/4，代码里有**八处** `//lab2` / `//lab3` / `//lab4` 空缺需要补回；此外 lab3 的 `RESTORE_ALL` 只适用于纯内核系统，本实验要求**扩展为用户态/内核态双向返回**。补回时注意：物理内存管理器叫 `default_pmm_manager`，内部仍是 Best-Fit。

---

## 一、部分一：用户态系统调用

### 提示词 0：扩展 `RESTORE_ALL` 支持用户态返回

> 在 lab3 的 `RESTORE_ALL` 基础上修改 `kern/trap/trapentry.S`，使其能从用户态 trapframe 正确恢复（重点：用户 `sp`、页表根、`sstatus` 的 SPP/SPIE）。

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

### 提示词 1：实现 `syscall()` 与九个 `sys_*`

> 涉及 `kern/syscall/syscall.c` 的 `//lab5 function1 YOUR CODE`，以及 `kern/trap/trap.c` 中 `exception_handler` 的 `CAUSE_USER_ECALL` 分支。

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

**生成的代码出了什么问题、怎么解决的：**

> 1. **`print_pgdir` 只有声明没有定义**：lab5 骨架的 `pmm.h` 声明了 `print_pgdir()`，但 `pmm.c` 里没有实现，`sys_pgdir` 一链接就报 `undefined reference`。在 `pmm.c` 补了一个按 Sv39 三级页表遍历的打印函数：能识别 1GB / 2MB 大页，并把连续且权限相同的 4KB 页合并成一行。
> 2. **`syscall()` 把 0 号当合法号**：最初的边界条件写成 `num >= 0`，0 会命中 `syscalls[0]` 的空槽；对未实现槽位（如 `SYS_clone`）也没有保护。改成 `num > 0 && num < NUM_SYSCALLS && syscalls[num] != NULL`，非法号统一返回 `-E_INVAL`，`[Test Syscall]` 通过。
> 3. **`RESTORE_ALL` 没有恢复 `sscratch`**：照搬 lab3 时 `sp` 恢复正确，但第一次从用户态返回后 `sscratch` 仍为 0；下一次用户 trap 的 `SAVE_ALL` 会把用户栈当成内核栈。补上“`SPP = 0` 时在恢复 `sp` 之前执行 `csrw sscratch, sp + 36*REGBYTES`”，并把中间值放在后续会被 `LOAD x5` 覆盖的 `t0` 里（在覆盖前完成 `csrw`）。
> 4. **`sys_fork` 传了 `stack = 0`**：`copy_thread()` 把 `esp == 0` 解释为“内核线程”，于是子进程的 `gpr.sp` 被写成内核地址，子进程第一次压栈就 store page fault。改为把 `current->tf->gpr.sp` 作为 `do_fork` 的第二个参数，子进程才能从父进程的用户栈继续。
> 5. **`divzero` 期望 `-1` 却打印 `0`**：GCC 13.2 认为除零是未定义行为，把 `1 / zero` 改写成了不含 `div` 的分支。用一个 `noinline + noipa` 的 `do_div(1, zero)` 保住 RISC-V `div` 除零返回 `-1` 的硬件语义，测试恢复为 `value is -1.`。

---

## 二、部分二：创建加载第一个用户进程

### 提示词 0：更新 `alloc_proc()` 与 `kernel_thread()`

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

### 提示词 1：实现 `init_main()` / `user_main()` 与 `do_execve()` / `load_icode()`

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

### 提示词 2：实现 `kernel_execve()` 与 `do_wait()`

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

**生成的代码出了什么问题、怎么解决的：**

> **问题 1：`true` / `false` 在工程里不存在。** `do_wait()` 第一版写成了 `if (has_kids) { ... }` 配 `true`/`false` 字面量，编译直接报 `error: 'true' undeclared`。原因是本仓库 `libs/defs.h:13` 只有 `typedef long long bool;`，没有引入 `<stdbool.h>`。改为 `0` / `1`（与 `vmm.c` 里 `bool found = 0;` 的写法一致）。**提示词修正**：在 `[RELY]` 中显式说明"本仓库只 typedef 了 `bool`，没有 `true`/`false` 字面量"。
>
> **问题 2：`kva2pa()` 不存在。** 规划阶段打算用 `kva2pa(mm->pgdir)` 把页表根转成物理地址写 satp，实际编译报隐式声明。工程里只有 `kern/mm/pmm.h:59` 的 `PADDR()` 与 `:73` 的 `KADDR()` 两个宏（`PADDR` 在 `kva < KERNBASE` 时会 panic）。全部改为 `PADDR(mm->pgdir)`。**提示词修正**：`[RELY]` 直接给出 `PADDR`/`KADDR` 的宏名、所在文件与 panic 行为，避免 AI 凭记忆编一个转换函数。
>
> **问题 3（设计层面，最容易错）：`do_execve()` 里名字拷贝与旧地址空间销毁的先后顺序。** 第一版先 `exit_mmap` + `mm_destroy` 旧 mm，再 `set_proc_name(current, name)`——但 `name` 指针通常位于用户栈上，此时那几页已经被回收，读到的是已释放页面。改为先在栈上 `local_name[PROC_NAME_LEN + 1]` 拷贝并截断，再销毁旧 mm，最后 `set_proc_name`。**提示词修正**：把这条从"实现细节"提升为 `[SPECIFICATION]` 中的显式 `Requirements`（时序要求），而不是指望模型自己发现。
>
> **问题 4：`do_wait()` 在"没有子进程"时不能睡眠。** `code/tools/test_lab5.c:50-58` 在 `init_main()` 入口就调用 `do_wait(-1, NULL)`，期望立即得到负返回值。第一版把"未找到子进程"也当成"继续等待"，`init_main` 直接挂死、测试打不出 `[Test Process Control]`。改为：`pid > 0` 查不到、或 `pid == 0` 一个子进程都没有时，立即 `return -E_BAD_PROC`。**提示词修正**：在 `[SPECIFICATION]` 的 Case 1 / Case 2 里明确"无子进程立即失败返回"，并附上测试源码位置。

---

## 三、部分三：复制用户进程 + 其余系统调用

### 提示词 0：实现 `do_fork()` / `copy_mm()` / `dup_mmap()` / `copy_range()`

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

### 提示词 1：实现 `do_exit()` / `do_yield()` / `do_kill()`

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

**生成的代码出了什么问题、怎么解决的：**

**提示词的两轮调整**

*第一轮：只给函数名。* 生成的代码把“建 VMA”“拷页”“建映射”揉在一起，子进程有页表项却没有 VMA 描述，`exit_mmap` 遍历时找不到区间。

*第二轮：把三层分工写死。* 在 `[GUARANTEE]` 与 `[SPECIFICATION]` 中明确 `do_fork` 造人、`copy_mm` 决定是否复制、`dup_mmap` 按 VMA、`copy_range` 按页；并加硬约束“必须先 `mm_map` 再 `copy_range`”“必须用 `page_insert` 而不是手写 PTE”。

**实际遇到的问题**

1. `page2kva()` 返回 `void *`，赋给 `uintptr_t` 在新版 GCC 下报 `-Wint-conversion`，改成 `void *` 即可。
2. `vmm.c` 里没有 `false` 定义（未引入 stdbool 宏），`copy_range(..., share)` 必须传 `0`。
3. `do_exit` 必须先切回内核页表再 `exit_mmap`，顺序反了会访问已释放的页。
4. `do_yield` 只置 `need_resched`，不能顺手 `schedule()`（会清掉标记，测试断言失败）。
5. `do_kill` 只对 `PROC_SLEEPING` 的进程调用 `wakeup_proc`，否则触发 warn。

---

## 四、迭代记录

| 轮次 | 提示词 | 出现的问题 | 如何修改提示词解决 |
|------|--------|-----------|-------------------|
| 1 | 部分三 · 提示词 0（fork 与地址空间复制） | 只给函数名时，生成代码把 VMA、拷页、建映射揉在一起，子进程有页表项却无 VMA | 在 GUARANTEE/SPECIFICATION 里写死四层分工，并加“先 mm_map 再 copy_range”“用 page_insert”的硬约束 |
| 2 | 部分三 · 提示词 1（退出与让出） | 生成代码在 do_exit 里先 exit_mmap 后切 satp；do_yield 里顺手调 schedule | 把“先切页表后回收”“只置标记不调度”写进 Requirements，并把测试断言抄进规格 |
