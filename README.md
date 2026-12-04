# 操作系统课程实验（riscv64-ucore）

本仓库为操作系统课程小组实验的交付仓库，实验平台为 **riscv64-ucore**（最小可执行内核 → 物理内存 → 中断 → 虚拟内存 → 线程 → 进程 → 调度 → 同步互斥 → 文件系统 → 页面置换）。

实验指导书：<http://oslab.mobisys.top/lab2026/_book/>（旧地址 <http://8.135.34.58/lab2026/_book/> 内容相同）

仓库内的工作文档（在 `main` 分支）：

- **lab1 任务分工与交付要求**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab1-tasks.md>
- **lab2 任务分工与交付要求**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab2-tasks.md>
- **lab2 部分三（Buddy System）设计思路**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab2-buddy-design.md>
- **lab2 收尾清单**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab2-closing-checklist.md>
- **lab3 任务分工与交付要求**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab3-tasks.md>
- **lab4 任务分工与交付要求**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab4-tasks.md>
- **lab5 任务分工与交付要求**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab5-tasks.md>
- **lab6 任务分工与交付要求**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab6-tasks.md>
- **在自备电脑上搭建实验环境**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/env-setup.md>
- **lab1 答辩复习材料**：<https://github.com/YSY-yt/os-lab-2026/blob/main/docs/lab1-review.md>

---

## 一、提交规范

**一个分支对应一次实验**，分支名为 `lab1`、`lab2`、……、`lab9`。

每个分支下包含两个文件夹：

```
labx/
├── code/                    # 本次实验实现后的源码
└── report/                  # 本次实验的报告材料
    ├── report.md            # 实验报告正文（Markdown）
    ├── prompt.md            # 本次实验使用的全部提示词汇总
    └── images/              # 报告中引用的测试截图
```

| 路径 | 内容 |
|------|------|
| `code/` | 本次实验实现后的完整代码，可直接 `make qemu` 编译运行 |
| `report/report.md` | 实验报告正文，按课程模板组织 |
| `report/prompt.md` | 本次实验用到的所有提示词，按 lab0.5 规定的四段式框架（`[PROMPT]` / `[RELY]` / `[GUARANTEE]` / `[SPECIFICATION]`）记录 |
| `report/images/` | `report.md` 中引用的全部截图 |

> 代码中形如 `//labN ... YOUR CODE` 的注释会按要求保留，并把 `YOUR CODE` 替换为组员学号。

---

## 二、实验进度

| 分支 | 实验主题 | 状态 |
|------|----------|------|
| `lab1` | 比麻雀更小的麻雀（最小可执行内核） | ✅ 已完成 |
| `lab2` | 物理内存和页表 | ✅ 已完成 |
| `lab3` | 断，都可以断（中断与异常） | ✅ 已完成 |
| `lab4` | 进程管理 | ✅ 已完成 |
| `lab5` | 用户程序 | ✅ 已完成 |
| `lab6` | 进程调度 | 🚧 进行中（分支已建、环境已适配） |
| `lab7` | 同步互斥 | 未开始 |
| `lab8` | 文件系统 | 未开始 |
| `lab9` | 页面置换与内存映射 | 未开始 |

---

## 三、实验环境

在 WSL2 的 Ubuntu 24.04 上搭建：

| 组件 | 版本 / 包名 |
|------|-------------|
| 交叉编译器 | `riscv64-unknown-elf-gcc` 13.2（`gcc-riscv64-unknown-elf`） |
| 二进制工具 | `binutils-riscv64-unknown-elf` |
| 模拟器 | `qemu-system-riscv64` 8.2（`qemu-system-misc`） |
| 调试器 | `gdb-multiarch` 15.1 |

### 常用命令

```bash
make            # 编译内核
make qemu       # 编译并启动 QEMU 运行
make debug      # 启动 QEMU 并暂停，开放 GDB 端口 1234
make gdb        # 连接 GDB 调试
```

---

## 四、小组成员

| 学号 | 姓名 | 角色 | 负责模块 |
|------|------|------|----------|
| 2412796 | 杨斯源 | 组长 | lab6 部分三：schedule 重构、前序补回与收口 |
| 2413628 | 黄乐仁 | 组员 | lab6 部分一：时钟节拍更新 + Round-Robin |
| 2410868 | 孙锘梵 | 组员 | lab6 部分二：PCB 调度字段 + Stride |
