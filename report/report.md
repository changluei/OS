# Lab 5 用户程序实验报告

小组成员为崔迪（2412439）、李子谦（2412819）和梁靖泽（2412852）。本报告汇总四个功能模块、两项 Challenge 和双重 GDB 分支任务。2026-12-03 在三人代码合并后的 `0a18276` 上复测，课程评分为 **130/130**。 [规格与提示词](prompt.md)

| 成员 | 分工 | 主要验证环境 |
| --- | --- | --- |
| 崔迪 | 模块二、Challenge 2 | RISC-V GCC 10.2、QEMU 11.0.2 |
| 李子谦 | 模块三、Challenge 1 | WSL2 Ubuntu 24.04.4、RISC-V GCC 10.2.0、QEMU 4.1.1 |
| 梁靖泽 | 模块一、模块四、双重 GDB | GCC 15.1.0、带调试符号的 QEMU 7.0.0、宿主 GDB 12.1 |
| 集成复测 | 课程评分、进程树回收与 COW | RISC-V GCC 10.2.0、QEMU 6.2.0 |

## 实验目标与整体流程

Lab 5 让 uCore 能够启动、复制和回收用户进程。init 创建负责装载的内核线程。ELF 映像、用户页表、用户栈和 Trapframe 准备完毕后，线程经 `sret` 从 S 态进入 U 态。用户程序用 `ecall` 请求内核服务。内核通过 Trapframe 接收参数并返回结果，`fork` 让父子从同一个用户返回点继续执行。调度和退出改变进程状态，父进程再用 `wait` 回收子进程。

实现依赖按 `装载和切换 → 系统调用 → 普通 fork → COW` 串起来。退出与等待共同完成资源回收。课程评分检查合并后的路径，COW 的共享状态和错误清理由用户用例与内核自检分别验证。

## 四个功能模块

### 模块一 用户态系统调用

梁靖泽负责。用户调用桩用 RV64 的 `a0` 传调用号，`a1–a5` 传参数，未使用的参数槽置零。`trap` 将当前帧挂到 `current->tf`，U 态 `ecall` 使保存的 `epc` 前移 4 字节。内核使用完整的 64 位调用号检查分发表边界和空槽，再把结果写回帧中的 `a0`。九个处理函数将参数交给进程服务或控制台，`wait` 和 `exec` 的用户地址由实际访问方校验。`pgdir` 只展示已映射的用户页及权限。 [用户调用桩](../code/user/libs/syscall.c) · [分发和封装](../code/kern/syscall/syscall.c)

规格覆盖非法调用号、有效调用的派发次数和返回点、PID 的整数范围，以及成功 `exec` 后的新现场。原调用桩无条件读取五个可变参数，还在 32 位返回值槽上执行了 64 位存储。改用固定参数和明确的寄存器约束后，`getpid` 的反汇编显示 `ecall` 后直接以 `sext.w` 取得有符号返回值。 [模块一提示词](prompt.md#模块一-用户态系统调用)

### 模块二 创建并加载第一个用户进程

崔迪负责。`proc_init` 创建 init，init 启动 `user_main` 并用 `do_wait` 回收其后代。`load_icode` 检查 ELF 文件头、程序头表、段范围和入口权限，按 `PT_LOAD` 建立用户映射，复制文件内容并清零 BSS。栈区预留 `USTACKSIZE`，初始映射栈顶四页。`kernel_execve` 经 `forkrets` 复用公共 Trap 返回路径，`epc` 指向 ELF 入口，`sp` 指向用户栈顶，清零 `sstatus.SPP` 后由 `sret` 进入 U 态。 [装载与等待实现](../code/kern/process/proc.c)

规格要求装载失败后清理临时地址空间，保留可继续执行的旧映像。为支持 ELF 源数据来自旧用户页，`do_execve` 先准备新映像，成功后再切换并释放旧地址空间。`do_wait` 支持任意子进程和指定 PID，先校验退出码写回地址，再回收 PID 登记、PCB 和内核栈。在关中断区检查子进程并设置 `WT_CHILD`，使退出方的唤醒能看到一致的进程状态。 [模块二提示词](prompt.md#模块二-创建并加载第一个用户进程)

第一次编译发现课程自定义布尔类型未提供 `true` 和 `false`，改用代码库约定的 `0` 和 `1`。部分装载失败的对照测试表明，`exit_range` 在一个 VMA 清理结束时过早回收了仍被其他 VMA 使用的中间页表。修正后，只有全部子页表均释放才回收这一级页表，可用物理页数量恢复到装载前。 [页表回收](../code/kern/mm/pmm.c)

### 模块三 复制用户进程

李子谦负责。`do_fork` 先准备 PCB、独立内核栈、地址空间和执行现场，之后才分配 PID 并把子进程登记到进程树和哈希表。`copy_thread` 使子进程的 `a0` 为 0，父进程得到子 PID。失败时回收已分配的资源。 [进程复制实现](../code/kern/process/proc.c)

`copy_mm` 的规格区分三种情况。内核线程沿用启动页表，`CLONE_VM` 共享同一 mm 并增加引用，普通 `fork` 则创建独立 mm 和根页表。`dup_mmap` 保留 VMA 的区间和权限，`copy_range` 跳过未映射的空洞，支持立即复制和 COW。父页在子进程复制失败后可处于合法的单引用 COW 状态，后续写入恢复写权限。 [虚拟内存](../code/kern/mm/vmm.c) · [物理页映射](../code/kern/mm/pmm.c) · [模块三提示词](prompt.md#一复制用户进程)

首次课程评分为 123/130。`forktest` 已打印通过，但用户进程退出后少了 3 个空闲物理页。临时统计发现 SLOB 空闲链表正好多出 12288 字节，说明整页留在堆中。修正 `kfree` 后，页对齐且已完全空闲的页面归还物理页分配器，仍含活对象的页继续留在堆中。再次评分为 130/130，`forktree` 的 31 个节点全部退出并通过 init 的内存回收断言。 [SLOB 实现](../code/kern/mm/kmalloc.c) · [SLOB 修正提示词](prompt.md#五测试后修正-slob-整页回收)

### 模块四 进程退出、让出与终止

梁靖泽负责。`do_exit` 先把活动页表切回启动页表并刷新 TLB，最后一个 mm 所有者释放用户映射和页表。退出进程保留退出码、PID、PCB 和内核栈，进入 `PROC_ZOMBIE`，唤醒等待的父进程并将自己的子进程交给 init。`do_wait` 读取退出码后完成最后的回收。 [进程控制实现](../code/kern/process/proc.c)

规格要求 `do_yield` 设置重调度请求，`do_kill` 在同一临界区验证目标、登记退出请求并唤醒可中断睡眠的目标。忙循环不主动调用 `yield`，因此 U 态时钟中断也需要登记重调度请求。S 态时钟中断仍负责维护计时。复核发现，一次调度期间也可能收到终止请求，故调度返回后重新检查 `PF_EXITING`。首次进入用户态可能经过 `forkrets`，所以 U 态同步异常在服务派发前也检查退出标志。 [时钟和 Trap 尾部](../code/kern/trap/trap.c) · [模块四提示词](prompt.md#模块四-进程退出让出与终止)

## Challenge 1 写时复制

李子谦负责。COW 保持父子页表独立，让两边先只读共享物理页。写入时检查 VMA、PTE 和引用计数，再分离页面或恢复写权限。`copy_to_user` 同样处理 COW，使 `waitpid` 等内核写回遵守进程间隔离。 [实现和测试提示词](prompt.md#模块三与-challenge-1) · [COW 用户用例](../code/user/cowtest.c)

| 叶子映射状态 | 页表与引用 | 事件及下一状态 |
| --- | --- | --- |
| 私有可写 | W=1，COW=0，通常 ref=1 | `fork` 后父子撤销硬件写权限，设置 COW，增加引用 |
| 共享 COW | W=0，COW=1，ref>1 | 合法写故障分配并复制一页，写入方持有私有可写页，旧页引用减一 |
| 单引用 COW | W=0，COW=1，ref=1 | 首次合法写故障直接恢复写权限，清除 COW 标志 |
| 真正只读 | W=0，COW=0 | 允许共享，写请求被拒绝 |
| 已撤销 | 当前 PTE 无效 | 退出或撤销映射使引用减一，最后一个引用释放物理页 |

成功处理缺页后由 CPU 重试原存储指令。物理页不足时保持原有 PTE、引用和内容。页表降权或解除共享后刷新 TLB，使硬件使用最新权限。`copy_to_user` 逐页分离并写入，遇到失败时此前成功写入的页面可保留结果。

Dirty COW 说明并发中的映射状态变化可能破坏写入授权。uCore 的验收关注同一防护原则，即用户态写故障和内核写回都要按当前映射验证权限。测试检查只读写回被拒绝、COW 写入只改动目标进程的数据，并在内存不足时保持映射和引用一致。内核自检核对实际页号和引用计数，用户测试核对进程能观察到的数据和退出码。

## Challenge 2 用户程序何时预加载

崔迪负责。**构建时把用户 ELF 链入内核镜像，运行时才建立用户进程的映射。** Makefile 先用 `tools/user.ld` 把用户程序链接成独立 ELF，再将其作为二进制数据嵌入内核。引导环境载入内核镜像时，这些字节一起进入物理内存。`user_main` 选中运行目标后，装载器才根据程序头复制数据、补零并创建用户页表和用户栈。`readelf -l` 显示 `testbss` 的可写段文件大小为 0，内存大小为 `0x400000`。这 4 MiB 在装载时分配并清零。 [构建规则](../code/Makefile) · [用户程序链接脚本](../code/tools/user.ld)

以 Linux 上常见的 `execve` 为例，内核按路径从文件系统取得 ELF 并建立文件映射，程序页可按需调入，动态链接程序还可由解释器装载共享库。Lab 5 采用镜像内嵌方式，可以直接验证 ELF 装载、地址空间切换和 U/S 特权级切换。

## 双重 GDB 分支任务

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

## 测试与验证

集成复测使用当前 Lab 5 代码，在临时容器用 QEMU 6.2 执行课程评分。该环境通过 `-kernel` 传入镜像，课程脚本负责测试和计分。**13 个用例均通过，得分 130/130。** 覆盖 `badsegment`、`divzero`、`softint`、`faultread`、`faultreadkernel`、`hello`、`testbss`、`pgdir`、`yield`、`badarg`、`exit`、`spin` 和 `forktest`。 [课程评分脚本](../code/tools/grade.sh)

| 测试 | 结果 |
| --- | --- |
| 模块二独立验证 | 用临时桩验证 `hello`、4 MiB BSS 清零、非法写回指针后重试、部分 ELF 装载失败回收，以及从旧用户栈上的 ELF 切入新映像。 |
| 模块一与四个人验证 | `Syscall` 自检检查 `getpid`、非法调用号和 `epc`。`Process Control` 自检检查让出标志与非法 PID。单项运行了 `yield`、`pgdir` 和两项非法读取测试。 |
| `forktree` | 集成复测输出 31 个树节点，全部退出并通过 `init check memory pass.`。 |
| `cowtest` | 集成复测在 128 MiB、64 MiB 均输出 `cowtest pass.` 和 `init check memory pass.`。覆盖数据、栈、跨页写、多代进程隔离、`waitpid` 写回和只读页保护。 |
| COW 内核自检 | 李子谦在 QEMU 4.1.1 上检查了物理页共享、引用计数、单引用恢复、深复制、非法写回和分配失败清理。128 MiB、64 MiB 均通过。 |
| SLOB 定向回归 | 临时副本在两种内存配置下通过交错申请与释放、活对象数据检查、重复回收和大块释放。 |

课程评分和用户用例验证了可观察的结果，内核自检补充页表与引用计数的证据。`CLONE_VM` 和 `do_fork` 的全部准备失败路径经过源码检查，其中只有部分分配失败获得定向运行覆盖。

## 与操作系统原理的对应

| 原理 | 实验中的体现 |
| --- | --- |
| 受控的特权级切换 | `ecall`、`stvec`、两套栈和 Trapframe 共同建立用户与内核边界。 |
| 进程状态与资源所有权 | 僵尸保留退出码和 PID。地址空间随最后一个 mm 所有者释放，PCB 和内核栈由父进程回收。 |
| 调度与等待唤醒 | `yield` 主动让出，用户时钟触发重调度，`WT_CHILD` 将父进程睡眠与子进程退出关联。 |
| 逻辑权限与硬件映射 | VMA 表达区域允许的访问，PTE 表达当前硬件权限。COW 用临时写保护触发按需分离，引用计数决定页何时可以释放。 |
| TLB 一致性 | 切换根页表、撤销映射和修改写权限后需要更新硬件翻译缓存。 |

本实验采用单核内核和启动映像内嵌程序的模型。多核同步与跨核 TLB shootdown、内核抢占、完整信号机制、文件后备映射与动态装载、页面换入换出属于本次实验范围以外的机制。

提示词按目标、依赖、接口和可观察结果组织。用独立用例检验实现假设，能区分用户态行为、内核状态和课程评分三类证据。
