#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 function2 2413628

/* Round-Robin 调度类
 *
 * 就绪进程用 run_queue.run_list 串成 FIFO 队列：新进程加到队尾，
 * pick_next 取队首。时间片用完由 proc_tick 置 need_resched，
 * trap() 返回用户态前调用 schedule() 完成切换。
 */

static void
RR_init(struct run_queue *rq) {
    list_init(&rq->run_list);
    rq->proc_num = 0;
    // 框架自测会直接断言该字段，必须在这里初始化
    rq->max_time_slice = MAX_TIME_SLICE;
}

static void
RR_enqueue(struct run_queue *rq, struct proc_struct *proc) {
    // 同一个 PCB 不能重复挂在就绪队列上；首次入队时 run_link 是自环
    assert(list_empty(&proc->run_link));
    // 新进程或上次时间片已耗尽时补满时间片
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice) {
        proc->time_slice = rq->max_time_slice;
    }
    proc->rq = rq;
    // list_add_before(head, elm) 等价于插入到队尾
    list_add_before(&rq->run_list, &proc->run_link);
    rq->proc_num++;
}

static void
RR_dequeue(struct run_queue *rq, struct proc_struct *proc) {
    assert(!list_empty(&proc->run_link) && proc->rq == rq);
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
RR_pick_next(struct run_queue *rq) {
    // 取队首进程但不出队：出队由框架 schedule() 负责
    list_entry_t *le = list_next(&rq->run_list);
    if (le == &rq->run_list) {
        return NULL;
    }
    return le2proc(le, run_link);
}

static void
RR_proc_tick(struct run_queue *rq, struct proc_struct *proc) {
    if (proc->time_slice > 0) {
        proc->time_slice--;
    }
    if (proc->time_slice == 0) {
        proc->need_resched = 1;
    }
}

struct sched_class default_sched_class = {
    .name = "RR_scheduler",
    .init = RR_init,
    .enqueue = RR_enqueue,
    .dequeue = RR_dequeue,
    .pick_next = RR_pick_next,
    .proc_tick = RR_proc_tick,
};
