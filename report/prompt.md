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

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

### 提示词 1：实现 `syscall()` 与九个 `sys_*`

> 涉及 `kern/syscall/syscall.c` 的 `//lab5 function1 YOUR CODE`，以及 `kern/trap/trap.c` 中 `exception_handler` 的 `CAUSE_USER_ECALL` 分支。

````markdown
[PROMPT]

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

**生成的代码出了什么问题、怎么解决的：**

> **待填写（负责人：黄乐仁）**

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
>
> **问题 5：没有完整运行环境时如何验证。** 本机 `make` 无法生成 `bin/kernel`（`page_insert`、`page_init`、`schedule`、`switch_to`、`sys_*` 属于其他模块，尚未补齐），因此采用两级静态验证：① `make obj/kern/process/proc.o` 单文件编译（`-Wall -Wno-unused`，0 warning，另加 `-Wextra` 复核）；② `riscv64-unknown-elf-ld -r obj/kern/process/proc.o obj/kern/trap/trapentry.o` 部分链接，确认 `kernel_execve()` 内联汇编里的 `j __trapret` 能解析到 `trapentry.S` 的 `.globl` 标签。**提示词修正**：`[RELY]` 里点明 `__trapret` 是现成汇编标签、`sp` 指向 trapframe 的约定，避免模型自造跳转或在 C 里手写恢复逻辑。

---

## 三、部分三：复制用户进程 + 其余系统调用

### 提示词 0：实现 `do_fork()` / `copy_mm()` / `dup_mmap()` / `copy_range()`

````markdown
[PROMPT]

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

### 提示词 1：实现 `do_exit()` / `do_yield()` / `do_kill()`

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
| 1 | | | |
