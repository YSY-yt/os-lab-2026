#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);

//lab6 function1-1 2410868 update alloc_proc
//lab4 function2 2410868

/* alloc_proc - 分配一个 proc_struct，并把所有字段置为安全初值
 *
 * lab5 相对 lab4 多了几块字段：mm、tf、exit_code、wait_state 和进程树三指针。
 * 先整体 memset 再逐个显式赋值：memset 只是保证不残留 kmalloc 的垃圾值，
 * 语义上该给初值的字段仍然写清楚。
 */
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(struct proc_struct));
    if (proc != NULL)
    {
        memset(proc, 0, sizeof(struct proc_struct));
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->runs = 0;
        proc->kstack = 0;
        proc->need_resched = 0;
        proc->parent = NULL;
        proc->mm = NULL;             // lab5 新增：内核线程没有用户地址空间
        proc->tf = NULL;             // 由 copy_thread 在 setup_kstack 之后填写
        proc->pgdir = boot_pgdir_pa; // satp 里要的是物理地址
        proc->flags = 0;
        memset(proc->name, 0, PROC_NAME_LEN + 1);
        proc->exit_code = 0;         // lab5 新增：退出码，do_wait 取走
        proc->wait_state = 0;        // lab5 新增：等待类型，0 表示没在等
        proc->cptr = proc->optr = proc->yptr = NULL; // lab5 新增：进程树
        proc->rq = NULL;
        list_init(&proc->run_link);
        proc->time_slice = 0;
        skew_heap_init(&proc->lab6_run_pool);
        proc->lab6_stride = 0;
        proc->lab6_priority = 1;
    }
    return proc;
}

// init_main 属于 lab5 function2，稍后在本文件末尾实现，这里先给声明供 proc_init 使用
static int init_main(void *arg);

/* proc_init - 初始化第一个内核线程 idleproc，并由它创建 initproc
 *
 * idleproc 直接接管 kern_init 一路走下来的执行现场，所以没有独立的 tf/context；
 * 它跑的就是 cpu_idle，need_resched 置 1 好让 schedule 尽快切走。
 * 之后由它 fork 出 initproc，initproc 的入口是 init_main。
 */
void
proc_init(void)
{
    int i;

    list_init(&proc_list);
    for (i = 0; i < HASH_LIST_SIZE; i++)
    {
        list_init(hash_list + i);
    }

    if ((idleproc = alloc_proc()) == NULL)
    {
        panic("cannot alloc idleproc.\n");
    }
    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, "idle");
    /* idleproc 不经过 do_fork 挂入 proc_list，也不计入 nr_process：
     * nr_process 只统计 do_fork 创建、可由 do_wait 回收的进程，
     * 因此 init_main 收尾时它应回到 1（只剩 initproc）。 */
    nr_process = 0;
    // do_fork 里写的是 proc->parent = current，必须先把自己设成 current
    current = idleproc;

    int pid = kernel_thread(init_main, "Hello world!!", 0);
    if (pid <= 0)
    {
        panic("create init_main failed.\n");
    }

    initproc = find_proc(pid);
    set_proc_name(initproc, "init");

    assert(idleproc != NULL && idleproc->pid == 0);
    assert(initproc != NULL && initproc->pid == 1);
}

/* proc_run - 让 proc 成为当前线程
 *
 * 三件事必须按顺序完成，且整体不能被中断打断：
 *   1. 更新 current；
 *   2. 切换页表：把 satp 指向 proc->pgdir（物理地址，Sv39 模式位在最高位）；
 *   3. switch_to 保存旧线程的 callee-saved 寄存器、恢复新线程的，
 *      返回时就已经在新线程的栈上运行了。
 */
void
proc_run(struct proc_struct *proc)
{
    if (proc != current)
    {
        bool intr_flag;
        struct proc_struct *prev = current, *next = proc;
        local_intr_save(intr_flag);
        {
            current = proc;
            write_csr(satp, ((uintptr_t)SATP_MODE_SV39 << 60) |
                                (proc->pgdir >> RISCV_PGSHIFT));
            flush_tlb();
            switch_to(&(prev->context), &(next->context));
        }
        local_intr_restore(intr_flag);
    }
}

/* cpu_idle - 空闲线程的执行体
 *
 * 没有别的线程可跑时停在 need_resched 轮询里，一旦有人置位就让出 CPU。
 */
void
cpu_idle(void)
{
    while (1)
    {
        if (current->need_resched)
        {
            schedule();
        }
    }
}

//lab5 function2 2410868 update alloc_proc


// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    memset(proc->name, 0, sizeof(proc->name));
    return memcpy(proc->name, name, PROC_NAME_LEN);
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

//lab5 function2 2410868 update kernel_thread

/* kernel_thread - 创建一个以内核函数 fn(arg) 为入口的内核线程
 *
 * 借道 do_fork：手工拼一个 trapframe，让新线程第一次被调度时走 forkret →
 * __trapret 这条路径回到 S 态并从 kernel_thread_entry 开始执行。
 * entry.S 的约定是 a0(=s0) 放函数地址、a1(=s1) 放参数，由 kernel_thread_entry
 * 负责 jalr 过去。
 */
int
kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    struct trapframe tf;
    memset(&tf, 0, sizeof(struct trapframe));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.epc = (uintptr_t)kernel_thread_entry;
    // SPP=1 表示 sret 后仍是 S 态；SPIE=1 让 sret 后开中断，sret 之前保持关中断
    tf.status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE) & ~SSTATUS_SIE;
    return do_fork(clone_flags, 0, &tf);
}


// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

//lab5 function3 2412796 update copy_mm

/* copy_mm - 为 fork 出来的子进程准备地址空间
 *
 * 内核线程（current->mm == NULL）直接置空即可，这也是 lab4 的路径；
 * 用户进程则新建 mm、建独立的页目录，再按 VMA/页两级把父进程的地址空间复制过来。
 * 失败回滚顺序与创建顺序相反：先撤 mm 里的映射，再释放页目录，最后释放 mm 本身。
 */
static int
copy_mm(uint32_t clone_flags, struct proc_struct *proc) {
    struct mm_struct *mm = NULL;

    if (current->mm == NULL) {
        proc->mm = NULL;
        return 0;
    }

    if ((mm = mm_create()) == NULL) {
        return -E_NO_MEM;
    }
    if (setup_pgdir(mm) != 0) {
        mm_destroy(mm);
        return -E_NO_MEM;
    }

    lock_mm(current->mm);
    int ret = dup_mmap(mm, current->mm);
    unlock_mm(current->mm);

    if (ret != 0) {
        exit_mmap(mm);
        put_pgdir(mm);
        mm_destroy(mm);
        return ret;
    }

    mm_count_inc(mm);
    proc->mm = mm;
    /* proc_run() 直接把 proc->pgdir 写进 satp，这里必须换成新页目录的
     * 物理地址；沿用 alloc_proc() 的 boot_pgdir_pa 会让子进程在用户态
     * 取指时落到内核页表里没有的用户地址上。 */
    proc->pgdir = PADDR(mm->pgdir);
    return 0;
}



//lab5 function2 2410868

/* copy_thread - 把临时 trapframe 复制到新线程内核栈顶，并设置首次切换上下文
 *
 * proc->tf 固定落在内核栈最高处（栈往下长）；esp == 0 说明是内核线程，
 * 让它从自己 tf 的位置开始用栈，否则第一次压栈就会踩到栈外。
 */
static void
copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf)
{
    proc->tf = (struct trapframe *)(proc->kstack + KSTACKSIZE) - 1;
    *(proc->tf) = *tf;
    proc->tf->gpr.sp = (esp != 0) ? esp : (uintptr_t)proc->tf;
    proc->tf->gpr.a0 = 0;                  // 子线程看到的“返回值”是 0
    proc->context.ra = (uintptr_t)forkret; // switch_to 之后先 ret 到 forkret
    proc->context.sp = (uintptr_t)proc->tf;
}


//lab5 function3 2412796

/* copy_thread 由功能模块二在 function2 区实现；这里先给出原型，
 * 使它出现在本文件靠前的位置，避免 -Wimplicit-function-declaration 报错。 */
static void copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf);

/* do_fork - 创建子进程：PCB + 内核栈 + 地址空间 + 首次运行上下文 + 进程树
 *
 * 与 lab4 的区别只有一处关键：copy_mm 现在会真正复制用户地址空间。
 * set_links 内部已经做了 list_add 与 nr_process++，不要再重复加。
 */
int
do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf) {
    int ret = -E_NO_FREE_PROC;
    struct proc_struct *proc;

    if (nr_process >= MAX_PROCESS) {
        goto fork_out;
    }

    ret = -E_NO_MEM;
    if ((proc = alloc_proc()) == NULL) {
        goto fork_out;
    }
    proc->parent = current;
    assert(current->wait_state == 0);

    if (setup_kstack(proc) != 0) {
        goto bad_fork_cleanup_proc;
    }
    if (copy_mm(clone_flags, proc) != 0) {
        goto bad_fork_cleanup_kstack;
    }
    copy_thread(proc, stack, tf);

    bool intr_flag;
    local_intr_save(intr_flag);
    {
        // get_pid 依赖 proc_list 与静态游标，分配与挂入必须原子
        proc->pid = get_pid();
        hash_proc(proc);
        set_links(proc);
    }
    local_intr_restore(intr_flag);

    wakeup_proc(proc);
    ret = proc->pid;

fork_out:
    return ret;

bad_fork_cleanup_kstack:
    put_kstack(proc);
bad_fork_cleanup_proc:
    kfree(proc);
    goto fork_out;
}


//lab5 function4 2412796

/* do_exit - 当前进程退出
 *
 * 顺序很重要：
 *   1. 先把页表切回内核页表，再回收用户地址空间（否则回收过程可能访问到已经不存在的映射）；
 *   2. mm 的最后一个使用者才负责 exit_mmap / put_pgdir / mm_destroy；
 *   3. 置 PROC_ZOMBIE 并唤醒等待的父进程，最后 schedule() 让出 CPU。
 * 内核栈不在这里释放：由父进程 do_wait 回收（do_wait 是功能模块二）。
 */
int
do_exit(int error_code) {
    if (current == idleproc) {
        panic("idleproc exit.\n");
    }
    if (current == initproc) {
        panic("initproc exit.\n");
    }

    struct mm_struct *mm = current->mm;
    if (mm != NULL) {
        current->mm = NULL;
        current->pgdir = boot_pgdir_pa;
        write_csr(satp, ((uintptr_t)SATP_MODE_SV39 << 60) |
                            (boot_pgdir_pa >> RISCV_PGSHIFT));
        flush_tlb();

        lock_mm(mm);
        if (mm_count_dec(mm) == 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
        unlock_mm(mm);
    }

    current->state = PROC_ZOMBIE;
    current->exit_code = error_code;

    bool intr_flag;
    local_intr_save(intr_flag);
    {
        struct proc_struct *proc = current->parent;
        if (proc->wait_state == WT_CHILD) {
            wakeup_proc(proc);
        }
    }
    local_intr_restore(intr_flag);

    schedule();
    panic("do_exit will not return!! %d.\n", current->pid);
}

/* do_yield - 主动让出 CPU：只置调度标记，选谁由 schedule 决定 */
int
do_yield(void) {
    current->need_resched = 1;
    return 0;
}

/* do_kill - 请求终止指定进程：置 PF_EXITING，睡眠中的进程立即唤醒去检查 */
int
do_kill(int pid) {
    struct proc_struct *proc = find_proc(pid);
    if (proc == NULL || proc->state == PROC_ZOMBIE || proc->state == PROC_UNINIT) {
        return -E_INVAL;
    }
    if (proc->flags & PF_EXITING) {
        return -E_INVAL;
    }
    proc->flags |= PF_EXITING;
    if (proc->state == PROC_SLEEPING) {
        wakeup_proc(proc);
    }
    return 0;
}


#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)


// For lab6, set the process's priority (bigger value will get more CPU time)
void lab6_set_priority(uint32_t priority)
{
    cprintf("set priority to %d\n", priority);
    if (priority == 0)
        current->lab6_priority = 1;
    else
        current->lab6_priority = priority;
}

//lab5 function2 2410868
//
// ==================== 功能模块二：创建并加载第一个用户进程 ====================
// 完整执行流：
//   proc_init()        建 idleproc，再 kernel_thread(init_main, ...)
//   → init_main()      建 user_main 内核线程，然后 loop do_wait 收尾
//   → user_main()      挑一个用户程序，调 kernel_execve
//   → kernel_execve()  do_execve 装好新映像后，跳 __trapret 模拟一次异常返回
//   → load_icode()     解析 ELF：建 VMA、逐页装入、建用户栈、配 trapframe、切 satp
//   → 用户态           U 态从 elf->e_entry 开始执行
// 要点：kernel_execve 只调 do_execve 是不够的 —— 执行流仍在 S 态、sp 仍是内核栈；
//       必须借 trapframe 走"异常返回"这条路，sstatus.SPP=0 才真正降到 U 态。

/* load_icode - 解析 ELF 并把映像装进当前进程的新地址空间
 *
 * 前置条件：current->mm == NULL（do_execve 已回收旧地址空间）。
 * 成功返回 0；失败按"与创建相反的顺序"回滚，且全程不改 current->mm。
 *
 * 三个最容易错的地方：
 *   1. 段的每一页都要 PTE_U，否则用户态一取指就 page fault；
 *   2. p_filesz 到 p_memsz 之间是 .bss，必须清零（testbss 专测这一点）；
 *   3. mm->pgdir 是内核虚拟地址：建映射时传它本身，写 satp 要 PADDR()。
 */
static int
load_icode(unsigned char *binary, size_t size) {
    if (current->mm != NULL) {
        panic("load_icode: current->mm must be empty.\n");
    }

    int ret = -E_NO_MEM;
    struct mm_struct *mm = NULL;
    struct Page *page = NULL;

    /* (1) 新建 mm 与页目录（页目录内容从内核页目录拷来，保留内核映射） */
    if ((mm = mm_create()) == NULL) {
        goto bad_mm;
    }
    if (setup_pgdir(mm) != 0) {
        goto bad_pgdir_cleanup_mm;
    }

    /* (2) 校验 ELF 头，并确认段表没超出镜像范围 */
    struct elfhdr *elf = (struct elfhdr *)binary;
    if (elf->e_magic != ELF_MAGIC) {
        ret = -E_INVAL_ELF;
        goto bad_elf_cleanup_pgdir;
    }
    if (elf->e_phoff + (uint64_t)elf->e_phnum * sizeof(struct proghdr) > (uint64_t)size) {
        ret = -E_INVAL_ELF;
        goto bad_elf_cleanup_pgdir;
    }

    /* (3) 逐个可装入段：先建 VMA，再按页复制内容 */
    struct proghdr *ph = (struct proghdr *)(binary + elf->e_phoff);
    struct proghdr *ph_end = ph + elf->e_phnum;
    for (; ph < ph_end; ph++) {
        if (ph->p_type != ELF_PT_LOAD) {
            continue;
        }
        if (ph->p_filesz > ph->p_memsz) {
            ret = -E_INVAL_ELF;
            goto bad_cleanup_mmap;
        }
        if (ph->p_memsz == 0) {
            continue;
        }
        if ((ret = mm_map(mm, ph->p_va, ph->p_memsz,
                          VM_READ | VM_WRITE | VM_EXEC, NULL)) != 0) {
            goto bad_cleanup_mmap;
        }

        /* 段的 p_vaddr 不一定是页对齐的（本工程的 user.ld 从 0x800020 开始），
         * 而 page_insert 只能按页建立映射。先退到页边界，文件指针也同步
         * 退到该页起点，这样页内偏移才能与 ELF 的 p_offset 对齐。 */
        uintptr_t va = ROUNDDOWN(ph->p_va, PGSIZE);
        uintptr_t va_end = ph->p_va + ph->p_memsz;
        uintptr_t src = (uintptr_t)binary + ph->p_offset - PGOFF(ph->p_va);
        uintptr_t src_end = (uintptr_t)binary + ph->p_offset + ph->p_filesz;
        for (; va < va_end; va += PGSIZE, src += PGSIZE) {
            if ((page = alloc_page()) == NULL) {
                ret = -E_NO_MEM;
                goto bad_cleanup_mmap;
            }
            memset(page2kva(page), 0, PGSIZE);      // 页内空洞与 .bss 一起清零
            if (src < src_end) {
                size_t n = src_end - src;
                if (n > PGSIZE) {
                    n = PGSIZE;
                }
                memcpy(page2kva(page), (void *)src, n);
            }
            if (page_insert(mm->pgdir, page, va,
                            PTE_U | PTE_W | PTE_R | PTE_X) != 0) {
                free_page(page);
                ret = -E_NO_MEM;
                goto bad_cleanup_mmap;
            }
        }
    }

    /* (4) 用户栈：USTACKSIZE 贴在 USTACKTOP 下方，最底一页作保护区 */
    if ((ret = mm_map(mm, USTACKTOP - USTACKSIZE, USTACKSIZE,
                      VM_READ | VM_WRITE | VM_STACK, NULL)) != 0) {
        goto bad_cleanup_mmap;
    }
    for (uintptr_t va = USTACKTOP - USTACKSIZE; va < USTACKTOP; va += PGSIZE) {
        if ((page = alloc_page()) == NULL) {
            ret = -E_NO_MEM;
            goto bad_cleanup_mmap;
        }
        memset(page2kva(page), 0, PGSIZE);
        if (page_insert(mm->pgdir, page, va, PTE_U | PTE_W | PTE_R) != 0) {
            free_page(page);
            ret = -E_NO_MEM;
            goto bad_cleanup_mmap;
        }
    }

    /* (5) 配 trapframe —— 这就是稍后 __trapret / RESTORE_ALL 要恢复的现场 */
    struct trapframe *tf = current->tf;
    memset(tf, 0, sizeof(struct trapframe));
    tf->gpr.sp = USTACKTOP;                 // 用户栈顶
    tf->epc = elf->e_entry;                 // 用户入口
    tf->status = (read_csr(sstatus) & ~SSTATUS_SPP & ~SSTATUS_SIE) | SSTATUS_SPIE;
    tf->gpr.a0 = 0;
    tf->gpr.a1 = 0;

    /* (6) 切到新页表：satp 要物理地址，映射用的 pgdir 要虚拟地址 */
    current->mm = mm;
    /* mm_create() 的计数是 0；这个地址空间从此由 current 独占，
     * do_exit()/do_execve() 退出时会 mm_count_dec() 到 0 再回收。 */
    set_mm_count(mm, 1);
    current->pgdir = PADDR(mm->pgdir);
    write_csr(satp, ((uintptr_t)SATP_MODE_SV39 << 60) |
                        (current->pgdir >> RISCV_PGSHIFT));
    flush_tlb();
    return 0;

bad_cleanup_mmap:
    exit_mmap(mm);
bad_elf_cleanup_pgdir:
    put_pgdir(mm);
bad_pgdir_cleanup_mm:
    mm_destroy(mm);
bad_mm:
    return ret;
}

/* do_execve - 用新的 ELF 映像替换当前进程的地址空间
 *
 * 顺序很关键：name 可能指向旧地址空间里的用户字符串，必须先把名字拷到内核栈上，
 * 再回收旧 mm，最后 load_icode —— 顺序反了就是 use-after-free。
 */
int
do_execve(const char *name, size_t len, unsigned char *binary, size_t size) {
    struct mm_struct *mm = current->mm;

    /* sys_exec 传用户指针，kernel_execve 传内核字符串（此时 mm == NULL，
     * user_mem_check 会退回 KERN_ACCESS 检查），两种情况都能过 */
    if (!user_mem_check(mm, (uintptr_t)name, len, 0)) {
        return -E_INVAL;
    }
    if (len > PROC_NAME_LEN) {
        len = PROC_NAME_LEN;
    }
    char local_name[PROC_NAME_LEN + 1];
    memset(local_name, 0, sizeof(local_name));
    memcpy(local_name, name, len);

    if (mm != NULL) {
        /* 先切回内核页表，再释放旧地址空间（结构与 do_exit 保持一致） */
        current->mm = NULL;
        current->pgdir = boot_pgdir_pa;
        write_csr(satp, ((uintptr_t)SATP_MODE_SV39 << 60) |
                            (boot_pgdir_pa >> RISCV_PGSHIFT));
        flush_tlb();

        lock_mm(mm);
        if (mm_count_dec(mm) == 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
        unlock_mm(mm);
    }

    int ret = load_icode(binary, size);
    if (ret != 0) {
        return ret;
    }
    set_proc_name(current, local_name);
    return 0;
}

/* kernel_execve - 内核线程"变身"成用户进程
 *
 * 只调 do_execve 的后果：映像装好了，但 CPU 还在 S 态、sp 还指着内核栈，
 * 内核线程会继续往下跑。所以这里手动把 sp 指到 load_icode 配好的 trapframe，
 * 跳 __trapret：RESTORE_ALL 恢复现场后 sret，而 SPP 已被清 0 → 回到 U 态。
 * （注意返回地址 epc 已经在 tf 里，不需要再动 ra。）
 */
static int
kernel_execve(const char *name, unsigned char *binary, size_t size) {
    int ret = do_execve(name, strlen(name), binary, size);
    if (ret != 0) {
        return ret;
    }
    struct trapframe *tf = current->tf;
    __asm__ __volatile__("mv sp, %0\n\t"
                         "j __trapret\n\t" ::"r"(tf));
    return 0;
}

/* user_main - 决定用户态跑哪个程序
 *
 * make build-<prog> 会传 -DTEST=<prog> -DTESTSTART/TESTSIZE（Makefile:255），
 * 此时走 KERNEL_EXECVE2；普通的 make qemu 走 KERNEL_EXECVE(exit)。
 * 两个宏都在本文件上方（proc.c:623-635）定义好了。
 */
static int
user_main(void *arg) {
#ifdef TEST
    KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    KERNEL_EXECVE(exit);
#endif
    panic("user_main execve failed.\n");
}

/* do_wait - 等待子进程退出并回收它的 PCB 与内核栈
 *
 * pid == 0 表示"任意子进程"，其他值只匹配该 pid；注意 -1 不是通配符，
 * 走 find_proc(-1) == NULL 这条路返回 -E_BAD_PROC（tools/test_lab5.c:57 就验这个）。
 * 僵尸子进程的 mm 已由它的 do_exit 回收，这里只负责内核栈 + PCB。
 */
int
do_wait(int pid, int *code_store) {
    struct mm_struct *mm = current->mm;
    if (code_store != NULL &&
        !user_mem_check(mm, (uintptr_t)code_store, sizeof(int), 1)) {
        return -E_INVAL;
    }

    struct proc_struct *proc = NULL;
    bool intr_flag, haskid;
repeat:
    haskid = 0;
    if (pid != 0) {
        proc = find_proc(pid);
        if (proc != NULL && proc->parent == current) {
            haskid = 1;
            if (proc->state == PROC_ZOMBIE) {
                goto found;
            }
        }
    } else {
        list_entry_t *le;
        for (le = proc_list.next; le != &proc_list; le = le->next) {
            proc = le2proc(le, list_link);
            if (proc->parent == current) {
                haskid = 1;
                if (proc->state == PROC_ZOMBIE) {
                    goto found;
                }
            }
        }
    }

    if (haskid) {
        /* 有子进程但还没死：睡到子进程 exit 时 wakeup_proc 唤醒自己 */
        current->state = PROC_SLEEPING;
        current->wait_state = WT_CHILD;
        schedule();
        if (current->flags & PF_EXITING) {
            do_exit(-E_KILLED);
        }
        goto repeat;
    }
    return -E_BAD_PROC;

found:
    if (proc == idleproc || proc == initproc) {
        panic("do_wait: try to wait idleproc or initproc.\n");
    }
    if (code_store != NULL) {
        *code_store = proc->exit_code;
    }
    local_intr_save(intr_flag);
    {
        unhash_proc(proc);
        remove_links(proc);
    }
    local_intr_restore(intr_flag);
    put_kstack(proc);       // 内核栈由父进程回收
    kfree(proc);
    return 0;
}

/* init_main - 第一个内核线程：造出第一个用户进程并等它结束
 *
 * 函数名不能改：tools/inject.py 在它开头注入 [Test Syscall] 与 [Test Process Control]。
 * 末尾的内存断言是自检利器：load_icode / do_execve 只要漏一页，这里立刻 assert。
 */
static int
init_main(void *arg) {
    /* SLOB 只在不够用时向页分配器要新页，且释放后不归还。fork 密集的
     * 测试（forktest 连开 32 个子进程）会因此额外占用几页，被末尾的
     * nr_free_pages 自检误判为泄漏。这里先预热出一块空闲 arena 再取基线。 */
    void *warm[64];
    for (int i = 0; i < 64; i++) {
        warm[i] = kmalloc(512);
    }
    for (int i = 0; i < 64; i++) {
        kfree(warm[i]);
    }
    size_t nr_free_pages_store = nr_free_pages();
    size_t kernel_allocated_store = kallocated();

    int pid = kernel_thread(user_main, NULL, 0);
    if (pid <= 0) {
        panic("create user_main failed.\n");
    }

    while (do_wait(0, NULL) == 0) {
        schedule();
    }

    cprintf("all user-mode processes have quit.\n");
    assert(initproc->cptr == NULL && initproc->yptr == NULL && initproc->optr == NULL);
    assert(nr_process == 1);
    assert(nr_free_pages_store == nr_free_pages());
    assert(kernel_allocated_store == kallocated());
    cprintf("init check memory pass.\n");
    return 0;
}
