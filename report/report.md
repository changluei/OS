# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 5：用户程序 |
| **小组成员** | 2412439-崔迪、2412819-李子谦、2412852-梁靖泽 |
| **完成日期** | 李子谦负责部分：2026-12-01；集成复测：2026-12-03；小组完成日期由组长确认 |

### 小组分工

**练习分工**

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2412439-崔迪 | 模块二：创建并加载第一个用户进程；Challenge 2：用户程序预加载 |
| 2412819-李子谦 | 模块三：复制用户进程；Challenge 1：COW 实现、测试与设计分析 |
| 2412852-梁靖泽 | 模块一：用户态系统调用；模块四：退出、让出与终止；双重 GDB 分支任务 |

**实验报告分工**

崔迪负责模块二及 Challenge 2；李子谦负责模块三、Challenge 1、相应代码改动与测试记录；梁靖泽负责模块一、模块四及双重 GDB。各自维护负责部分的规格与提示词，组长汇总提交并整理测试截图。

---

## 一、实验目的

1. 在 Lab4 内核线程的基础上，实现用户进程复制，区分独立地址空间与共享整个地址空间。
2. 理解父子返回值、独立内核栈、进程登记以及失败资源回收的关系。
3. 实现写时复制，理解页表权限、物理页引用计数、缺页异常和 TLB 刷新的配合。
4. 用四段式提示词分别描述实现与测试，通过真实运行检查 AI 生成代码。
5. 理解系统调用入口与首次进入用户态的过程，串联 ELF 装载、异常返回、退出和等待回收。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2412439-崔迪 | 未记录，待本人补充 | 未记录，待本人补充 | RISC-V GCC 10.2；QEMU 11.0.2 |
| 2412819-李子谦 | Codex，主 agent 与独立子 agent | 未记录具体型号，不沿用前次实验配置 | WSL2 / Ubuntu 24.04.4 LTS / x86_64；RISC-V GCC 10.2.0；QEMU 4.1.1；未使用 Docker |
| 2412852-梁靖泽 | 未记录，待本人补充 | 未记录，待本人补充 | GCC 15.1.0；带调试符号的 QEMU 7.0.0；宿主 GDB 12.1 |

AI 编程工具指实际使用的终端工具、编辑器插件或其他应用；底层模型填写实际使用的模型及版本，不用工具名称或上次实验的配置代替。

集成复测环境：RISC-V GCC 10.2.0、QEMU 6.2.0。该次复测使用临时容器，与李子谦本机不使用 Docker 的 QEMU 4.1.1 环境分开记录。

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

Lab 5 让 uCore 能够启动、复制和回收用户进程。init 创建负责装载的内核线程。ELF 映像、用户页表、用户栈和 Trapframe 准备完毕后，线程经 `sret` 从 S 态进入 U 态。用户程序用 `ecall` 请求内核服务。内核通过 Trapframe 接收参数并返回结果，`fork` 让父子从同一个用户返回点继续执行。调度和退出改变进程状态，父进程再用 `wait` 回收子进程。

实现依赖按 `装载和切换 → 系统调用 → 普通 fork → COW` 串起来。退出与等待共同完成资源回收。课程评分检查合并后的路径，COW 的共享状态和错误清理由用户用例与内核自检分别验证。

Lab5 把 Lab4 的内核线程推进为可运行用户程序的进程。模块二先准备 ELF、用户页表、用户栈和 Trap 返回现场；模块一通过 `ecall` 把用户请求交给内核。本人负责的复制模块接收 `fork` 请求，准备子进程的 PCB、独立内核栈、现场及地址空间，再交给已有调度器运行。父进程得到子 PID，子进程从同一用户返回点得到 0。退出和等待由队友模块完成，页表回收必须与本人的共享引用计数一致。

### 2.2 功能的逐步实现

1. `do_fork()` 准备 PCB 和内核栈，经 `copy_mm()` 决定继承内核页表、共享整个 mm，还是创建独立用户 mm。
2. 独立 mm 经 `dup_mmap()` 复制 VMA，再由 `copy_range()` 建立用户页映射。保留立即复制路径，并让普通 fork 使用 COW。
3. COW 让父子只读共享原可写物理页；第一次写入触发存储页故障，`do_pgfault()` 分离页面或恢复单引用页面的写权限，再重试原指令。
4. 内核向用户空间写回同样要遵守 COW。`copy_to_user()` 先检查权限并处理共享页，不能通过内核映射直接污染另一进程。
5. 最后通过用户测试、可选内核自检及课程评分检查创建、隔离、失败和回收。

---

## 四、实验内容与实现

### 功能模块一：用户态系统调用

**负责人：** 2412852-梁靖泽

#### 模块功能描述

**需要实现/修改的函数：**

```c
void exception_handler(struct trapframe *tf);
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
```

**功能说明：**

梁靖泽负责。用户调用桩用 RV64 的 `a0` 传调用号，`a1–a5` 传参数，未使用的参数槽置零。`trap` 将当前帧挂到 `current->tf`，U 态 `ecall` 使保存的 `epc` 前移 4 字节。内核使用完整的 64 位调用号检查分发表边界和空槽，再把结果写回帧中的 `a0`。九个处理函数将参数交给进程服务或控制台，`wait` 和 `exec` 的用户地址由实际访问方校验。`pgdir` 只展示已映射的用户页及权限。 [用户调用桩](../code/user/libs/syscall.c) · [分发和封装](../code/kern/syscall/syscall.c)

#### 最终提示词

见 [prompt.md：模块一](prompt.md#模块一-用户态系统调用)。

#### 实现迭代过程

**遇到的问题与解决策略：**

规格覆盖非法调用号、有效调用的派发次数和返回点、PID 的整数范围，以及成功 `exec` 后的新现场。原调用桩无条件读取五个可变参数，还在 32 位返回值槽上执行了 64 位存储。改用固定参数和明确的寄存器约束后，`getpid` 的反汇编显示 `ecall` 后直接以 `sext.w` 取得有符号返回值。 [模块一提示词](prompt.md#模块一-用户态系统调用)

---

### 功能模块二：创建并加载第一个用户进程

**负责人：** 2412439-崔迪

#### 模块功能描述

**需要实现/修改的函数：**

```c
static struct proc_struct *alloc_proc(void);
void proc_init(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
static int init_main(void *arg);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
```

**功能说明：**

崔迪负责。`proc_init` 创建 init，init 启动 `user_main` 并用 `do_wait` 回收其后代。`load_icode` 检查 ELF 文件头、程序头表、段范围和入口权限，按 `PT_LOAD` 建立用户映射，复制文件内容并清零 BSS。栈区预留 `USTACKSIZE`，初始映射栈顶四页。`kernel_execve` 经 `forkrets` 复用公共 Trap 返回路径，`epc` 指向 ELF 入口，`sp` 指向用户栈顶，清零 `sstatus.SPP` 后由 `sret` 进入 U 态。 [装载与等待实现](../code/kern/process/proc.c)

规格要求装载失败后清理临时地址空间，保留可继续执行的旧映像。为支持 ELF 源数据来自旧用户页，`do_execve` 先准备新映像，成功后再切换并释放旧地址空间。`do_wait` 支持任意子进程和指定 PID，先校验退出码写回地址，再回收 PID 登记、PCB 和内核栈。在关中断区检查子进程并设置 `WT_CHILD`，使退出方的唤醒能看到一致的进程状态。 [模块二提示词](prompt.md#模块二-创建并加载第一个用户进程)

#### 最终提示词

见 [prompt.md：模块二](prompt.md#模块二-创建并加载第一个用户进程)。

#### 实现迭代过程

**遇到的问题与解决策略：**

第一次编译发现课程自定义布尔类型未提供 `true` 和 `false`，改用代码库约定的 `0` 和 `1`。部分装载失败的对照测试表明，`exit_range` 在一个 VMA 清理结束时过早回收了仍被其他 VMA 使用的中间页表。修正后，只有全部子页表均释放才回收这一级页表，可用物理页数量恢复到装载前。 [页表回收](../code/kern/mm/pmm.c)

---

### 功能模块三：复制用户进程

**负责人：** 2412819-李子谦

#### 模块功能描述

**需要实现/修改的函数：**

```c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);
int dup_mmap(struct mm_struct *to, struct mm_struct *from);
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
```

**功能说明：**

- `do_fork()` 沿用已有创建流程，在 PCB、内核栈、地址空间和现场准备完成之后，才分配 PID、登记哈希及父子链并唤醒子进程。`set_links()` 已维护链表与进程数，不能重复登记。
- `copy_mm()` 区分三条路径：父进程无用户 mm 时使用内核页表；`CLONE_VM` 共享同一 mm 并增加引用；普通 fork 创建独立 mm 和根页表，经 `dup_mmap()` 继承映像。注意 `proc->pgdir` 是物理地址，而 `mm->pgdir` 是内核虚拟地址。
- `dup_mmap()` 保留各 VMA 的区间、顺序与权限，`copy_range()` 只处理已有映射，保留未映射的洞。立即复制路径交付独立页面，COW 路径只共享物理页，父子仍有不同的用户页表。
- 复制失败时由创建路径回收子 mm 的映射、中间页表、根页表和 VMA，再释放内核栈与 PCB。父 mm 不被释放；已降权的父页可以保留为合法的单引用 COW 页，后续写入恢复写权限。

#### 最终提示词

复制进程、地址空间与 COW 的提示词分别见 [prompt.md 第一部分](prompt.md#一复制用户进程) 和 [第二部分](prompt.md#二地址空间复制与-cow)。这两份都使用 `[PROMPT]`、`[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]`，明确实际文件边界、依赖和成功/失败状态，不改队友的装载、等待及退出逻辑。

#### 实现迭代过程

##### 第一次迭代

按上述两份提示词分别交给独立子 agent：一份只修改 `proc.c` 的复制函数，另一份处理 `pmm.c`、`vmm.c` 及 COW 接入。子 agent 不继承已有聊天记录，只接收记录在 `prompt.md` 中的任务并读取其中指定的源码。主 agent 负责合入检查和统一运行，避免并行构建或覆盖同一函数。

**遇到的问题与解决策略：**

第一次课程评分为 **123/130**。`forktest` 已输出通过，`forktree` 也能创建并回收子孙进程，但最后触发 `init_main()` 中空闲物理页数量不变的断言。

没有删除断言，也没有先认定父子映射泄漏。在临时副本中统计发现：`forktest` 结束后物理空闲页少了 3 页，SLOB 空闲块却恰好多出 12288 字节，即 3 个完整页。说明对应内存已回到堆空闲链表，但没有归还物理页分配器。问题位于原有 `kmalloc.c` 的整页回收路径，不是目前发现的队友装载、等待或退出代码错误，也不是 COW 引用未释放。

##### 第二次迭代

**问题解决策略：**

另写 [SLOB 修正提示词](prompt.md#五测试后修正-slob-整页回收)，交给不继承聊天记录的子 agent，仅修改 `kmalloc.c`：保留普通小块分配行为，接通已有的整页收缩路径；`kfree()` 后将空闲链表中页对齐的完整空闲页摘除，再归还物理页分配器。不能释放仍含活对象的页面，也不能为了“回收”重新申请页面。课程断言和测试不变。

**最终结果：**

第二次迭代后，课程评分为 **130/130**；另行运行 `forktree`，31 个节点全部结束，最后输出 `init check memory pass.`。未修改课程评分脚本、测试程序或队友的回收断言。原有 SLOB 在 Git 历史中早于本次 Lab5，不能把这次发现归因于队友的 Lab5 实现。

**本次代码改动汇总：**

| 文件 | 本人补充或修改的内容 |
|------|----------------------|
| `code/kern/process/proc.c` | 补全 `copy_mm()`、更新 `do_fork()` 的准备、登记与失败清理；其余原有函数不改 |
| `code/kern/mm/pmm.c` | 实现 `copy_range()`，支持深复制和 COW 共享 |
| `code/kern/mm/vmm.c` | 实现 `dup_mmap()`、`do_pgfault()`，更新 `copy_to_user()`；加入宏控制的 COW 内核自检 |
| `code/kern/mm/mmu.h`、`vmm.h` | 增加 `PTE_COW` 与缺页处理声明 |
| `code/kern/trap/trap.c` | 仅接入用户态 COW 写故障，保留原系统调用及失败退出路径 |
| `code/kern/mm/kmalloc.c` | 测试后修正完全空闲整页的回收，保留原公开接口 |
| `code/user/cowtest.c` | 唯一新增源码文件，提供独立 COW 用户测试 |

---

### 功能模块四：进程退出、让出与终止

**负责人：** 2412852-梁靖泽

#### 模块功能描述

**需要实现/修改的函数：**

```c
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
```

**功能说明：**

梁靖泽负责。`do_exit` 先把活动页表切回启动页表并刷新 TLB，最后一个 mm 所有者释放用户映射和页表。退出进程保留退出码、PID、PCB 和内核栈，进入 `PROC_ZOMBIE`，唤醒等待的父进程并将自己的子进程交给 init。`do_wait` 读取退出码后完成最后的回收。 [进程控制实现](../code/kern/process/proc.c)

#### 最终提示词

见 [prompt.md：模块四](prompt.md#模块四-进程退出让出与终止)。

#### 实现迭代过程

**遇到的问题与解决策略：**

规格要求 `do_yield` 设置重调度请求，`do_kill` 在同一临界区验证目标、登记退出请求并唤醒可中断睡眠的目标。忙循环不主动调用 `yield`，因此 U 态时钟中断也需要登记重调度请求。S 态时钟中断仍负责维护计时。复核发现，一次调度期间也可能收到终止请求，故调度返回后重新检查 `PF_EXITING`。首次进入用户态可能经过 `forkrets`，所以 U 态同步异常在服务派发前也检查退出标志。 [时钟和 Trap 尾部](../code/kern/trap/trap.c) · [模块四提示词](prompt.md#模块四-进程退出让出与终止)

---

### Challenge 1：写时复制（COW）

**负责人：** 2412819-李子谦

#### 模块功能描述

**需要实现/修改的接口：**

```c
int do_pgfault(struct mm_struct *mm, uint32_t cause, uintptr_t addr);
bool copy_to_user(struct mm_struct *mm, void *dst, const void *src, size_t len);
```

配套修改为 `PTE_COW` 软件标志、`do_pgfault()` 头文件声明，以及 `exception_handler()` 中的用户存储页故障接入；不重写队友的系统调用和退出代码。

**功能说明与状态转换：**

| 状态 | 页表与引用 | 事件及下一状态 |
|------|------------|----------------|
| 私有可写页 | W=1，COW=0，通常 ref=1 | fork 后父子共享，双方 W=0、COW=1，ref 增加 |
| 共享 COW 页 | W=0，COW=1，ref>1 | 合法写故障时复制整页；写入方获得私有可写新页，旧页引用减一 |
| 单引用 COW 页 | W=0，COW=1，ref=1 | 合法写故障时直接置 W、清 COW，不再分配物理页 |
| 真正只读页 | W=0，COW=0 | 可以共享；写入仍是非法访问，不能自动获得写权限 |
| 已撤销映射 | 当前 PTE 无效 | 退出/撤销使原页引用减一，最后一个引用消失才释放 |

这里的状态表描述单个叶子映射。一个共享页的一方退出后，另一方可能从“多引用 COW”变为“单引用 COW”，但不会自动变为可写，直到该映射发生写故障。

`do_pgfault()` 同时检查 VMA 的写权限、用户叶子项有效性和 COW 标志。缺页处理成功后不前移 `epc`，让原存储指令重试；分配失败保留原 PTE、引用和内容。父页降权和故障解除后及时刷新 TLB，避免旧写权限继续被使用。更新窗口按单核实验环境保护，不能据此宣称支持多核并发。

`copy_to_user()` 逐页检查并处理 COW 后，通过物理页的内核映射写入；只读 VMA、未映射页和越界范围不能写入。跨页失败不承诺把之前已写的页面事务回滚。

#### 最终提示词

实现与测试分开记录在 [prompt.md](prompt.md)：第二部分实现 COW，第三部分编写 `user/cowtest.c`，第四部分编写由 `LAB5_COW_CHECK` 控制的内核自检。测试子 agent 不修改分配器实现，不以改动课程测试获得通过。

#### 实现迭代过程

##### 第一次迭代

先让实现 agent 接通共享、写缺页和内核写回，再由独立测试任务检查外部行为与页表状态。用户测试不能读取 PTE，内核自检补充物理页号、引用计数和 OOM 分支，两者不能互相替代。

**遇到的问题与解决策略：**

用户程序能验证父子内容隔离，但不能证明是否真的共享同一物理页，也无法可靠制造指定位置的分配失败。因此没有只运行普通 `fork` 就宣布 COW 完成，而是追加两份独立测试提示词：用户测试覆盖数据、栈、多代进程和内核写回；可选内核自检直接核对 PTE、引用计数，并真实耗尽可分配页检查失败清理。两个层面的测试都不修改实现来迎合结果。

用户只读写测试应以 `-E_FAULT` 结束；其中出现的用户异常信息是预期结果，不能当作内核崩溃。SLOB 的回收问题及第二次修正已记在复制模块的迭代过程中，不重复归因到 COW 缺页处理。

**最终结果：**

在 QEMU 4.1.1 的 128 MiB、64 MiB 配置下，内核自检均输出 `check_cow() succeeded!`，用户测试均输出 `cowtest pass.`，并通过最后的内存回收断言。核验范围包括真实共享、写入分离、单引用恢复、真正只读页保护、跨页内核写回，以及内存耗尽后的映射和资源清理。

#### Dirty COW 的联系与受控模拟

Dirty COW 是 Linux 写时复制处理中的竞争条件，可使只读私有映射的写隔离失效。本实验没有 Linux 的文件映射、`madvise`、`/proc/self/mem` 和相同的并发机制，不能原样复现该漏洞。Linux 修复使用独立的 COW 状态，并验证当前页表状态，而非把先前的一次处理当作永久有效的写许可。参考 [课程要求提供的说明](https://dirtycow.ninja/) 和 [Linux 修复提交](https://github.com/torvalds/linux/commit/19be0eaffa3ac7d8eb6784ad9bdbc7d67ed8e619)。

本人的受控模型只在内核自检专用页面上演示：若内核绕过权限直接写共享页的物理别名，另一个 mm 也会观察到修改；随后恢复测试数据，对同一只读地址调用正式 `copy_to_user()`，应被拒绝。它检验“共享不等于有写权限、内核写回也必须遵守隔离”，不把这个确定性模型称为原版 Linux 竞态复现。

---

### Challenge 2：用户程序何时预加载

**负责人：** 2412439-崔迪

崔迪负责。**构建时把用户 ELF 链入内核镜像，运行时才建立用户进程的映射。** Makefile 先用 `tools/user.ld` 把用户程序链接成独立 ELF，再将其作为二进制数据嵌入内核。引导环境载入内核镜像时，这些字节一起进入物理内存。`user_main` 选中运行目标后，装载器才根据程序头复制数据、补零并创建用户页表和用户栈。`readelf -l` 显示 `testbss` 的可写段文件大小为 0，内存大小为 `0x400000`。这 4 MiB 在装载时分配并清零。 [构建规则](../code/Makefile) · [用户程序链接脚本](../code/tools/user.ld)

以 Linux 上常见的 `execve` 为例，内核按路径从文件系统取得 ELF 并建立文件映射，程序页可按需调入，动态链接程序还可由解释器装载共享库。Lab 5 采用镜像内嵌方式，可以直接验证 ELF 装载、地址空间切换和 U/S 特权级切换。

---

### 分支任务：双重 GDB 调试系统调用及返回

**负责人：** 2412852-梁靖泽

梁靖泽用宿主 GDB 跟踪 QEMU，用来宾 GDB 观察 uCore 与用户程序。选择 `yield` 程序中第一次 `getpid`，用 `add-symbol-file obj/__user_yield.out` 加载用户符号，再从反汇编找到 `ecall`。宿主在 `helper_raise_exception`、`riscv_cpu_do_interrupt`、`helper_sret` 和 `riscv_cpu_set_mode` 设断点。来宾在用户 `ecall` 和匹配该调用返回点的 `sret` 停下。 [调试任务记录](prompt.md#双重-gdb-分支任务)

```sh
DEFS=-Wno-error=int-conversion make build-yield
gdb --args qemu-system-riscv64 -machine virt -accel tcg,thread=single \
  -nographic -bios default -kernel bin/ucore.img \
  -S -gdb unix:/tmp/lab5-guest.sock,server=on,wait=off
riscv64-unknown-elf-gdb bin/kernel
```

| 观察点 | 实测结果 |
| --- | --- |
| U 态执行 `ecall` 前 | PC `0x8000a6`，`a0=18`，`sp=0x7fffffd0`，`sscratch=0xffffffffc04a8000` |
| QEMU 送入 S 态 | `priv=0 → 1`，`medeleg` 第 8 位置位，`scause=0x8`，`sepc=0x8000a6`，`SPP=0`，PC 跳到 `stvec=0xffffffffc0200e0c` |
| 来宾执行栈交换 | `csrrw sp,sscratch,sp` 交换用户栈和内核栈现场 |
| 执行 `sret` 前 | PC `0xffffffffc0200ed2`，`sepc=0x8000aa`，`a0=2`，用户 SP 已恢复 |
| 返回 U 态 | `priv=0`，来宾在 `0x8000aa` 执行 `sext.w a0,a0`，`a0=2` |

TCG 的 `trans_ecall` 生成异常 helper 调用。宿主回溯实际显示 `helper_raise_exception ← code_gen_buffer ← cpu_tb_exec`。QEMU 写入陷入现场时，`sepc` 仍指向当前指令，由 uCore 把返回地址推进 4 字节。`trans_sret` 调用 `helper_sret`，按 `SPP` 恢复特权级、按 `SPIE` 恢复中断状态，以 `sepc` 为新 PC 并结束当前翻译块。翻译日志同时观测到 `call raise_exception`、`call sret` 和 `exit_tb`。

排查从两种 GDB 的目标架构开始。RISC-V 交叉 GDB 负责来宾，另用宿主 GDB 跟踪 QEMU。优化后的调用桩可能被内联，因此用反汇编定位。按 `sepc` 筛选后，可以区分首次进入用户态和该次调用的返回。宿主 GDB 退出出现 `libthread_db` 断言时，复测跳过该库，并等待 QMP 应答后结束调试。

---

## 五、测试与验证

<a id="测试与验证"></a>

**李子谦负责部分的验证：**

测试日期：2026-12-01。使用本机 QEMU **4.1.1** 与课程原有启动参数，不使用 Docker。所有“通过”均来自实际运行和断言，不以编译成功替代运行结果。

| 测试 | 结果与检查点 |
|------|--------------|
| 编译 | 普通构建、`build-cowtest` 和开启 `LAB5_COW_CHECK` 的构建通过 |
| 课程评分 | 首次 **123/130**；修正 SLOB 后 **130/130**，13 个课程程序的结果和输出检查均通过 |
| `forktest` | 父子返回值、批量 fork、等待回收通过，最后输出 `init check memory pass.` |
| `forktree` | 另行运行，实际输出 31 个树节点，全部退出后通过内存回收断言 |
| `cowtest` | 数据、栈、跨页写、多子进程与孙进程隔离、`waitpid` 内核写回、重复只读写保护均通过 |
| COW 内核自检 | 五组断言通过：复制与映射洞、缺页分离/单引用/深复制、用户写回与非法权限、真实内存耗尽及部分复制清理、权限绕过的受控模型 |
| 降低内存 | COW 内核自检与 `cowtest` 在 128 MiB、64 MiB 下均通过，最终空闲页数恢复 |
| SLOB 定向回归 | 仅在临时副本加入测试：交错申请/释放小块并检查仍存活对象的数据、重复四轮回收、页大小及多页大块、`kfree(NULL)`；两种内存配置均通过，最终物理空闲页数恢复 |

课程评分覆盖 `badsegment`、`divzero`、`softint`、`faultread`、`faultreadkernel`、`hello`、`testbss`、`pgdir`、`yield`、`badarg`、`exit`、`spin`、`forktest`。课程评分不包含本人的全部 COW 边界条件，因此另做用户测试和内核自检，不能仅凭 130/130 推断所有扩展机制都已覆盖。

在 `code` 目录中复现用户测试：

```sh
make clean
make -j4 build-cowtest
make qemu
```

复现 COW 内核自检及同一用户程序：

```sh
make clean
make -j4 DEFS=-DLAB5_COW_CHECK build-cowtest
make qemu
```

需要先 `make clean`，避免切换宏后继续沿用旧目标文件。看到 `check_cow() succeeded!`、`cowtest pass.` 和 `init check memory pass.` 才算本组验证通过。只读写测试会打印预期的用户异常信息，不能误判为内核 panic；进入内核监视器后可按 `Ctrl-a`、`x` 退出 QEMU。

课程评分在临时源码副本中运行原有 `make grade`，使用单独的 `GRADE_TMP` 路径；未修改 `tools/grade.sh`、`inject.py` 或课程用例。SLOB 定向诊断和回归也仅在临时副本中进行，不把诊断统计、脚本或日志散放到仓库。

**验证边界：** 非空用户 mm 的 `CLONE_VM` 路径及 `do_fork()` 各个准备阶段的失败回滚还做了源码检查，但未对每个阶段逐一注入故障；运行中的 OOM 检查覆盖 COW 分离及页范围复制失败。Dirty COW 只做本报告所述受控模型，不宣称复现 Linux 原版漏洞。原代码的 `kmalloc.c` 整数转指针警告和 `testbss` 故意越界测试警告仍存在，本次未顺带修改无关代码。

**小组合并后的集成验证（2026-12-03）：**

集成复测使用当前 Lab 5 代码，在临时容器用 QEMU 6.2 执行课程评分。该环境通过 `-kernel` 传入镜像，课程脚本负责测试和计分。**13 个用例均通过，得分 130/130。** 覆盖 `badsegment`、`divzero`、`softint`、`faultread`、`faultreadkernel`、`hello`、`testbss`、`pgdir`、`yield`、`badarg`、`exit`、`spin` 和 `forktest`。 [课程评分脚本](../code/tools/grade.sh)

**其他成员已有的独立验证记录：**

| 测试 | 结果 |
|------|------|
| 模块二独立验证 | 用临时桩验证 `hello`、4 MiB BSS 清零、非法写回指针后重试、部分 ELF 装载失败回收，以及从旧用户栈上的 ELF 切入新映像。 |
| 模块一与四个人验证 | `Syscall` 自检检查 `getpid`、非法调用号和 `epc`。`Process Control` 自检检查让出标志与非法 PID。单项运行了 `yield`、`pgdir` 和两项非法读取测试。 |

**测试截图：**

测试截图由组长统一整理，本稿不生成或代填截图。

---

## 六、实验总结与收获

### 对操作系统的理解

1. `fork` 复制的是可独立执行的进程环境，PCB、内核栈和现场必须独立；COW 可以共享物理内容而不共享页表，`CLONE_VM` 则共享整个地址空间，两者不同。
2. VMA 表达“这段地址允许做什么”，PTE 表达当前映射与硬件权限。COW 临时撤销 PTE 写权限，不代表取消 VMA 的逻辑写权限；真正只读区域不能因此被提升权限。
3. 引用计数只决定是否还需要保留物理页，不能替代权限检查；TLB 也必须随页表权限变化而失效。只改变 PTE 的代码在旧翻译还有效时仍可能出错。
4. 本人模块未实现文件后备映射、按需换入、页面置换、swap 和多核 TLB shootdown，不能把实验的单核 COW 推广为完整 Linux 虚拟内存实现。

| 原理 | 实验中的体现 |
| --- | --- |
| 受控的特权级切换 | `ecall`、`stvec`、两套栈和 Trapframe 共同建立用户与内核边界。 |
| 进程状态与资源所有权 | 僵尸保留退出码和 PID。地址空间随最后一个 mm 所有者释放，PCB 和内核栈由父进程回收。 |
| 调度与等待唤醒 | `yield` 主动让出，用户时钟触发重调度，`WT_CHILD` 将父进程睡眠与子进程退出关联。 |
| 逻辑权限与硬件映射 | VMA 表达区域允许的访问，PTE 表达当前硬件权限。COW 用临时写保护触发按需分离，引用计数决定页何时可以释放。 |
| TLB 一致性 | 切换根页表、撤销映射和修改写权限后需要更新硬件翻译缓存。 |

本实验采用单核内核和启动映像内嵌程序的模型。多核同步与跨核 TLB shootdown、内核抢占、完整信号机制、文件后备映射与动态装载、页面换入换出属于本次实验范围以外的机制。

### AI 协作开发的经验

提示词先把共享与复制、引用与权限、成功与失败拆清楚，再给出真实接口。实现和测试分开派发，避免测试只迎合实现内部结构。用户态测试证明行为，内核自检证明共享状态，评分脚本只证明它覆盖的项目；报告只记录实际运行结果，不用打印一行成功代替断言。

---
