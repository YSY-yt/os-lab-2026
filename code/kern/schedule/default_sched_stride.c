#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>
#include <stdio.h>

//lab6 function3 2410868

// Stride 调度器：用斜堆（优先队列）维护就绪进程，堆顶就是 stride 最小者。
// pass = BIG_STRIDE / priority，进程每被选中一次就把自己的 stride 加上 pass。
#define BIG_STRIDE 0x7FFFFFFF

// 斜堆的比较函数：返回 -1 表示 a 的 stride 更小（a 优先）。
// lab6_stride 是 32 位无符号数，会回绕；直接比较大小在回绕后会选错进程。
// 由于任意两进程的 stride 差不超过 BIG_STRIDE（0x7FFFFFFF），把差值按有符号
// 32 位解释即可得到正确的先后顺序。
static int
proc_stride_comp_f(void *a, void *b)
{
    struct proc_struct *p = le2proc(a, lab6_run_pool);
    struct proc_struct *q = le2proc(b, lab6_run_pool);
    int32_t c = (int32_t)(p->lab6_stride - q->lab6_stride);
    if (c > 0) return 1;
    else if (c == 0) return 0;
    else return -1;
}

static void
stride_init(struct run_queue *rq) {
    list_init(&(rq->run_list));
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}

static void
stride_enqueue(struct run_queue *rq, struct proc_struct *proc) {
    if (proc->time_slice <= 0) {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool, &(proc->lab6_run_pool), proc_stride_comp_f);
    rq->proc_num++;
}

static void
stride_dequeue(struct run_queue *rq, struct proc_struct *proc) {
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool, &(proc->lab6_run_pool), proc_stride_comp_f);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
stride_pick_next(struct run_queue *rq) {
    if (rq->lab6_run_pool == NULL) {
        return NULL;
    }
    struct proc_struct *proc = le2proc(rq->lab6_run_pool, lab6_run_pool);
    if (proc->lab6_priority == 0) {
        proc->lab6_priority = 1;
    }
    proc->lab6_stride += BIG_STRIDE / proc->lab6_priority;
    return proc;
}

static void
stride_proc_tick(struct run_queue *rq, struct proc_struct *proc) {
    if (proc->time_slice > 0) {
        proc->time_slice--;
    }
    if (proc->time_slice == 0) {
        proc->need_resched = 1;
    }
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};
