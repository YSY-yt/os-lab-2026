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

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

### 提示词 1：实现 Stride 调度模块

> 在 `kern/schedule/default_sched_stride.c` 的 `//lab6 function3 YOUR CODE` 处实现六个接口与 `stride_sched_class`。

````markdown
[PROMPT]

[RELY]

[GUARANTEE]

[SPECIFICATION]
````

**生成的代码出了什么问题、怎么解决的：**

> **待填写（负责人：孙锘梵）**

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
| 1 | | | |
