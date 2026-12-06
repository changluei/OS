# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 5：用户程序 |
| **小组成员** | 2412439-崔迪、2412819-李子谦、2412852-梁靖泽 |
| **完成日期** | 2026-12-05 |

### 小组分工

**练习分工**

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2412439-崔迪 | 模块二：创建并加载第一个用户进程；Challenge 2：用户程序预加载 |
| 2412819-李子谦 | 模块三：复制用户进程；Challenge 1：COW 实现、测试与设计分析 |
| 2412852-梁靖泽 | 模块一：用户态系统调用；模块四：退出、让出与终止；双重 GDB 分支任务 |

**实验报告分工**

崔迪整理首个用户进程的装载、等待回收和预加载分析。李子谦整理进程复制、COW 设计及相关验证。梁靖泽整理系统调用、进程控制和双重 GDB 调试记录。各模块的规格、提示词与测试结果汇总在本报告中。

---

## 一、实验目的

1. 在 Lab 4 的内核线程基础上装载首个用户程序，理解 ELF 装载、用户栈和首次进入 U 态的条件。
2. 接通系统调用、进程复制、退出和等待回收，通过双重 GDB 观察 `ecall` 与 `sret` 的执行过程。
3. 实现写时复制，验证页表权限、引用计数、缺页处理和 TLB 刷新如何配合，以及失败时如何回收资源。
4. 用四段式提示词描述内核接口及其约束，通过用户用例、内核自检和课程评分验证 AI 辅助实现。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型（参考 Lab 4） | 备注 |
|------|------------|---------|------|
| 2412439-崔迪 | Claude Code | DeepSeek V4 Flash | RISC-V GCC 10.2；QEMU 11.0.2 |
| 2412819-李子谦 | Claude Code | DeepSeek V4 Flash | WSL2 / Ubuntu 24.04.4 LTS / x86_64；RISC-V GCC 10.2.0；QEMU 4.1.1 |
| 2412852-梁靖泽 | Claude Code | DeepSeek V4 Flash | GCC 15.1.0；带调试符号的 QEMU 7.0.0；宿主 GDB 12.1 |

---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

Lab 5 在 Lab 4 内核线程的基础上加入用户进程。init 创建负责装载的内核线程。ELF 映像、用户页表、用户栈和 Trapframe 准备完毕后，线程经 `sret` 从 S 态进入 U 态。用户程序用 `ecall` 请求内核服务，内核通过 Trapframe 接收参数并返回结果。`fork` 为子进程准备独立的 PCB、内核栈和现场。父子从同一处用户代码继续执行，父进程得到子 PID，子进程得到 0。进程可主动让出 CPU 或由用户态时钟中断触发调度。退出时释放用户地址空间的引用，父进程再用 `wait` 领取退出码并回收剩余资源。

### 3.2 功能的逐步实现

1. **接通系统调用。** 固定寄存器 ABI 和异常返回规则，使 `fork`、`wait`、`exit` 等服务可从用户态调用。
2. **启动首个用户进程。** `init_main` 创建装载线程。装载器准备 ELF 映射、用户栈和 Trapframe，公共恢复路径把控制权交给首个用户程序，使用户态接口可以实际运行。
3. **复制已运行的用户进程。** `do_fork()` 准备独立 PCB 和内核栈，`copy_mm()` 决定继承启动页表、共享同一 mm 或创建独立 mm。独立 mm 需要复制 VMA，再为已有用户页建立映射。
4. **完成进程生命周期。** `yield` 和用户态时钟为其他进程提供运行机会，`kill` 登记终止请求，`exit` 和 `wait` 分别处理地址空间和僵尸进程回收。
5. **加入写时复制。** 普通 `fork` 可让父子共享原可写页，由写故障按需分离。`copy_to_user()` 在内核向用户空间写回时遵守同样的映射和权限约束。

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

用户调用桩用 RV64 的 `a0` 传调用号，`a1–a5` 传参数，未使用的参数槽置零。`trap` 将当前帧挂到 `current->tf`，U 态 `ecall` 使保存的 `epc` 前移 4 字节。内核使用完整的 64 位调用号检查分发表边界和空槽，再把结果写回帧中的 `a0`。九个处理函数将参数交给进程服务或控制台，`wait` 和 `exec` 的用户地址由实际访问方校验。`pgdir` 只展示已映射的用户页及权限。 [用户调用桩](../code/user/libs/syscall.c) · [分发和封装](../code/kern/syscall/syscall.c)

#### 最终提示词

<details>
<summary>用户态系统调用提示词</summary>

```text
[PROMPT]
任务：把 Lab 5 的 RV64 用户态 ecall 接到内核分发、进程服务和 Trap 返回。完成 code/kern/trap/trap.c 的模块一异常入口、code/kern/syscall/syscall.c 的分发与九个处理函数。必要时修正 code/user/libs/syscall.c 中同一 ABI 的发起端，或在 code/kern/mm/pmm.c 末尾补齐已有的 print_pgdir 声明所对应的只读诊断实现。由同一独立子 agent 按下方模块四提示词实现进程控制及所需的用户态时钟调度。
操作要求：直接编辑真实工作区。保留 lab5 注释，用 2412852 替换所属 YOUR CODE。保留模块二的 ELF、wait 和模块三的 copy_mm、do_fork、dup_mmap、copy_range；不写 COW 或其测试，不改课程测试或 Makefile，不写报告，不提交 Git。代码辅助函数保持文件内部作用域。可在 /tmp 建独立副本，以免测试构建或临时代码污染工作区。
输出要求：逐项给出实际改动、交叉编译和 QEMU 验证结果、遇到的 bug 及未覆盖部分。请记录编译器和 QEMU 版本。遇到其他模块依赖时明确区分真实代码和临时联调层。

[RELY]
libs/unistd.h 中课程已注册 exit、fork、wait、exec、yield、kill、getpid、putc、pgdir，syscalls 用指定下标建稀疏表。a0 为调用号，a1–a5 为五个 XLEN 参数槽。trap() 在派发前将当前帧挂到 current->tf，结束时恢复旧帧，用户态返回前处理 PF_EXITING 与 need_resched。trapentry.S 已根据 SPP 恢复上下文和 sscratch，不需要改动。CAUSE_USER_ECALL 是 8，ecall 长 4 字节。
proc.h 已声明 do_exit、do_fork、do_wait、do_execve、do_yield、do_kill。copy_thread 令子进程保存的 a0 为 0。do_wait 和 do_execve 在实际使用指针前借助 mapped_mem_check 校验 VMA 与有效用户 PTE，do_wait 另用 copy_to_user。load_icode 成功时就地将当前帧替换为新程序的入口、栈和状态。cputchar 可输出控制台字符。pmm.h 声明 print_pgdir(void)，当前树还没有对应定义，核对实际代码。tools/test_lab5.c 检查 getpid、非法编号和 epc；tools/grade.sh 有用户程序现有输出约束。

[GUARANTEE]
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
如需补全已有 print_pgdir 或修正用户库，保留其已有公开接口和调用号。

[SPECIFICATION]
exception_handler
Pre-Condition：tf 为同步异常现场；U 态系统调用具有有效的 current 和 current->tf。
Post-Condition：U 态 ecall 令保存的 epc 前移 4，再进入 syscall。返回时使用交付给 Trap 恢复的现场。
Case：Lab 3 的内核态非法指令、断点及其他诊断行为保持原语义，S 态 ecall 不进入用户分发表。无法处理的用户异常终止故障进程，以免在同一故障指令上循环。普通缺页的兜底退出路径应便于模块三在此前接入可恢复的 COW 缺页处理，不实现 COW。用户故障后 init 仍应回收进程并通过空闲页检查。
syscall
Pre-Condition：当前 PCB 挂有 Trapframe，寄存器来自用户态。
Post-Condition：使用完整 XLEN 宽度验证下标，已注册调用派发一次；正常返回将 int 结果携带至保存的 a0。未知、空洞、负值位形和超出表长的编号返回 -E_INVAL。
Requirements：验证必须在任何下标访问前完成。成功 exec 的新入口、sp、status 不被旧帧覆盖。返回负数应保留有符号语义。
sys_exit、sys_fork、sys_wait、sys_exec、sys_yield、sys_kill
Pre-Condition：arg 至少有 a1–a5 的快照。
Post-Condition：依次转交 error_code，fork 的默认 flags/当前用户 sp/当前帧，wait 的 pid/可选退出码指针，exec 的 name/len/binary/size，yield，以及 kill 的 pid；传递服务返回值。指针和长度按 RV64 宽度传递，复用 do_wait/do_execve 的校验，封装不解引用用户指针。传入超出 int 表示范围的 wait/kill PID 应拒绝，避免截断到另一个有效 PID。
sys_getpid、sys_putc、sys_pgdir
Pre-Condition：current 有效。
Post-Condition：分别返回当前 PID、写出一个字符后返回 0、只读展示当前用户页表后返回 0。页表展示限定于已映射的用户页与权限；不分配页表，也不暴露内核地址或物理地址。
用户侧调用桩
Pre-Condition：维持现有用户库入口类型和 a0/a1–a5 约定。
Post-Condition：仅依赖实参提供的值，未用参数明确初始化；汇编对 C 编译器声明寄存器数据流，返回 32 位 int 时不以 64 位访存覆盖相邻栈数据。用实际反汇编或优化级别下的执行验证，避免裸 va_arg 读取未传入参数和违规宽度写回。
```

[提示词原始记录](prompt.md#模块一-用户态系统调用)

</details>

#### 实现迭代过程

##### 第一次迭代

**遇到的问题**　原调用桩无条件读取五个可变参数，还在 32 位返回值槽上执行了 64 位存储。

**解决策略**　在规格中明确 RV64 参数槽、非法调用号的处理、`ecall` 返回点、PID 的整数范围和成功 `exec` 后的新现场。调用桩改用固定参数与明确的寄存器约束。

**最终结果**　反汇编显示 `getpid` 的 `ecall` 后以 `sext.w` 取得有符号返回值。课程 `Syscall` 自检验证了 `getpid`、非法调用号和 `epc` 前移。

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

`proc_init` 创建 init，init 启动 `user_main` 并用 `do_wait` 回收其后代。`load_icode` 检查 ELF 文件头、程序头表、段范围和入口权限，按 `PT_LOAD` 建立用户映射，复制文件内容并清零 BSS。栈区预留 `USTACKSIZE`，初始映射栈顶四页。`kernel_execve` 经 `forkrets` 复用公共 Trap 返回路径，`epc` 指向 ELF 入口，`sp` 指向用户栈顶，清零 `sstatus.SPP` 后由 `sret` 进入 U 态。 [装载与等待实现](../code/kern/process/proc.c)

`RESTORE_ALL` 根据保存的 `sstatus.SPP` 区分返回 U 态和 S 态。返回 U 态前把内核栈顶写入 `sscratch`，下一次用户 Trap 进入时可用 `csrrw sp,sscratch,sp` 切到内核栈。处理 S 态 Trap 时 `sscratch` 为 0，返回 S 态时保持该约定。恢复 `sstatus`、`sepc` 和通用寄存器后，最后才从 Trapframe 恢复 `sp`，随后执行 `sret`。 [Trap 入口与恢复](../code/kern/trap/trapentry.S)

规格要求装载失败后清理临时地址空间，保留可继续执行的旧映像。为支持 ELF 源数据来自旧用户页，`do_execve` 先准备新映像，成功后再切换并释放旧地址空间。`do_wait` 支持任意子进程和指定 PID，先校验退出码写回地址，再回收 PID 登记、PCB 和内核栈。在关中断区检查子进程并设置 `WT_CHILD`，使退出方的唤醒能看到一致的进程状态。 [模块二提示词](prompt.md#模块二-创建并加载第一个用户进程)

#### 最终提示词

<details>
<summary>创建并加载第一个用户进程提示词</summary>

````text
[PROMPT]
任务：我负责 Lab5 模块二。请按下面规格重新实现 code/kern/process/proc.c 中首个用户进程的创建、ELF 装载和等待回收，打通从内核线程到用户程序的启动链。
操作要求：用 apply_patch 修改真实文件，保留 lab5 标记并署名 2412439。当前代码已有实现，其他模块也已接通；只改本模块的九个函数和必要的 static 辅助函数，不改队友的 fork、COW、系统调用、退出、调度及 Trap 汇编，也不改 Makefile、课程测试、报告或提交 Git。复用已有页表回收代码，不删断言。沿用现有构建目录；需要额外文件或目录先问我。
输出要求：以真实源码为准完成，说明改动、失败清理和实际验证结果。运行 hello、testbss、exit 和 cowtest 检查启动与回收，记录所用工具版本；切换用例时确认实际启动了目标程序。未执行的测试明确说明，不靠改输出或断言获得通过。

[RELY]
先读 proc.c/proc.h、vmm.h、pmm.h、memlayout.h、elf.h、trap.h、sync.h、error.h 和 kern/process/entry.S，不用读其他报告。
proc_struct 的 mm、pgdir、tf、kstack、state、parent/cptr/optr/yptr、exit_code、wait_state 描述进程资源和关系；proc->pgdir 是物理地址，mm->pgdir 是内核虚拟地址。mm_count 决定最后一个地址空间所有者何时释放资源。
可复用 do_fork、copy_thread、set_links/remove_links、hash_proc/unhash_proc、find_proc、set_proc_name、wakeup_proc、schedule，以及 mm_create/mm_map、pgdir_alloc_page、exit_mmap/mm_destroy、copy_to_user、local_intr_save/restore。set_links 已维护进程数，不要重复增加。
setup_pgdir/put_pgdir、mapped_mem_check 和 load_elf_segment 是当前文件已有辅助函数，可核对后复用。user_mem_check 只检查虚拟区域，不能代替实际页面及访问权限检查；copy_to_user 已处理 COW，wait 写回必须使用它。
kernel_thread_entry 从 s0 取入口、s1 取参数；forkrets(tf) 进入公共恢复路径并执行 sret。可用 SSTATUS_SPP/SPIE/SIE、PTE_U/R/W/X、USTACKTOP/USTACKSIZE、PGSIZE 和 boot_pgdir_pa/va。项目用 0、1 表示 bool。
现有 KERNEL_EXECVE/KERNEL_EXECVE2 和 TEST/TESTSTART/TESTSIZE 选择内核中嵌入的用户 ELF；保留这些宏的接口和课程要求的输出。

[GUARANTEE]
static struct proc_struct *alloc_proc(void);
void proc_init(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
static int init_main(void *arg);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
以上签名不变。允许本模块必要的 static 辅助函数，不新增公开接口。

[SPECIFICATION]
## alloc_proc
Pre-Condition：内核堆可用，尚未给新进程分配 PID、内核栈或用户空间。
Post-Condition：成功返回初始化完整的 PCB：PROC_UNINIT、pid=-1，mm/tf/parent 为空，context 和计数等初值正确，使用启动页表，链表头有效；不登记进程或改变进程数。
Case：申请失败返回 NULL，不留下已登记的进程或其他资源。

## proc_init
Pre-Condition：内存、页表和内核堆已初始化，处于启动阶段，尚未运行普通用户进程。
Post-Condition：建立进程链表和 PID 哈希，idle 为 PID 0 且成为 current，使用启动栈；init 为 PID 1、父进程为 idle，已正确登记且可运行。
Case：分配失败应明确报告启动错误，不发布无效的 idle/init。
Requirements：保持已有调度接口，不重复登记 init 或重复修改 set_links 已维护的计数。

## kernel_thread
Pre-Condition：current 有效，fn 是可调用的内核入口，arg 和 clone_flags 符合现有接口。
Post-Condition：通过已有创建路径生成独立内核栈和现场，入口及参数符合 kernel_thread_entry 约定，首次恢复运行于 S 态；成功返回子 PID，失败返回错误。
Requirements：临时现场先清零，SPP/SPIE/SIE 设置正确，沿用 CLONE_VM 语义，不另写一套 fork 或进程登记逻辑。

## init_main
Pre-Condition：当前为 init 内核线程，用户程序尚未启动，创建和等待接口可用。
Post-Condition：创建 user_main，等待并回收用户进程及过继后代；全部结束后 init 保持存活，子链为空、进程数恢复为 idle/init 两个，空闲页恢复到启动用户程序前的基线。
Case：创建失败明确报错；正常结束保留 all user-mode processes have quit.、init check memory pass. 输出和原有回收断言。
Requirements：不能为了通过测试调整基线、删除断言或让 init 调用退出。

## user_main
Pre-Condition：当前内核线程具有有效内核栈和 Trapframe，嵌入 ELF 的链接符号可用。
Post-Condition：有 TEST 时选指定程序，否则保持默认 exit，使用对应 ELF 的真实起点和大小调用 kernel_execve；成功进入用户程序，失败传回错误。
Requirements：保留按构建目标选择程序的方式，不硬编码某次测试或绕过 ELF 装载。

## kernel_execve
Pre-Condition：从内核线程启动用户程序，current->tf 位于有效内核栈，name 为合法内核字符串，binary/size 指向可读 ELF 缓冲区。
Post-Condition：装载成功后经公共 Trap 恢复路径进入 U 态，不再执行旧内核线程的后续指令；装载失败返回错误，不进入无效现场。
Requirements：不能只调用 do_execve 后直接返回；跳入恢复路径前防止中断破坏准备好的现场。

## do_execve
Pre-Condition：current 及其 Trapframe 有效；来自用户的名称、长度和 ELF 指针不能直接信任。
Post-Condition：成功返回 0，进程名称和映像更新，后续异常返回使用新入口；失败返回错误，原地址空间、现场及名称仍可用。
Case 1：对名称做有界复制，拒绝零长度 ELF、区间溢出、未映射或不可读的源地址，不能仅检查 VMA 就直接解引用。
Case 2：ELF 来源于旧用户空间时，先完成新映像准备，再切换和释放旧空间；不能先释放源页面。
Requirements：不改系统调用 ABI，不覆盖队友的分发和 Trap 返回逻辑。

## load_icode
Pre-Condition：binary 指向已验证可读的 size 字节缓冲区，current->tf 有效，允许保留旧 mm 直到新映像准备成功。
Post-Condition：成功返回 0，新 mm、页表、引用计数及进程 pgdir 一致；入口为 ELF 入口，用户 sp 为 USTACKTOP，SPP 清零、SPIE 置位、SIE 清零。失败返回 -E_INVAL_ELF、-E_NO_MEM 或实际错误，并释放本次 VMA、映射和各级页表，不破坏旧映像。
Case 1：验证 ELF64、小端、RISC-V、可执行类型、头及程序头表尺寸；拒绝文件越界、整数溢出、p_filesz 大于 p_memsz、页取整后重叠的段、栈区冲突和不可执行的入口。
Case 2：按 PT_LOAD 分配用户页，保留段权限，复制文件字节，将 BSS 和初始页面剩余部分清零；可写叶子项同时满足 RISC-V 的读权限要求。
Case 3：预留 USTACKSIZE，映射并清零栈顶四页，保留栈底保护；不把未映射部分当成已分配页面。
Requirements：准备成功后才切换活动页表并刷新 TLB、同步指令取值；旧 mm 引用归零才释放，不能破坏 CLONE_VM 或 COW 的共享引用。

## do_wait
Pre-Condition：current 是有效进程，调用路径允许睡眠；pid 和可选的 code_store 都可能不合法。
Post-Condition：成功回收一个符合条件的僵尸子进程并返回 0；code_store 非空时先正确写回退出码，再移除 PID、父子链接并释放 PCB、内核栈。失败返回错误，不能留下半回收状态。
Case 1：pid=0 可等待任意直接子进程；正 PID 只等待指定直接子进程。非法 PID、非本人子进程或没有符合条件的孩子返回 -E_BAD_PROC。
Case 2：孩子仍在运行时设置 PROC_SLEEPING/WT_CHILD 并等待，唤醒后重新检查；收到 PF_EXITING 时沿原有终止路径处理。
Case 3：NULL 表示不取退出码；用户进程的其他地址须同时满足可写 VMA 与有效用户映射，经 copy_to_user 写回，不能绕过 COW。内核线程 mm=NULL 时保留合法内核地址检查。地址非法返回 -E_INVAL；写回失败不回收该子进程，允许重试。
Requirements：检查孩子、发布等待状态与睡眠之间不能丢失唤醒，保持原中断状态。do_exit 已处理用户 mm，wait 不重复释放；成功回收后再次等待同一 PID 应失败。
````

[提示词原始记录](prompt.md#一首个用户进程的创建装载与回收)

</details>

#### 实现迭代过程

##### 第一次迭代

**遇到的问题**　首次编译发现课程自定义布尔类型未提供 `true` 和 `false`。部分 ELF 装载失败的对照测试还发现，清理完一个 VMA 后，`exit_range` 可能过早释放仍被其他 VMA 使用的中间页表。

**解决策略**　布尔值沿用代码库约定的 `0` 和 `1`。原提示词集中修改 `proc.c`，联调根据对照测试增加了 `pmm.c` 的回收修正，等中间页表的所有子项均失效再释放该页表。 [页表回收](../code/kern/mm/pmm.c)

**最终结果**　部分装载失败后，可用物理页数恢复到装载前。用临时桩验证了 `hello`、4 MiB BSS 清零、非法写回地址后重试，以及从旧用户空间的 ELF 切换到新映像。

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

<details>
<summary>用户进程复制提示词</summary>

````text
[PROMPT]
任务：我负责 Lab5 复制用户进程这一块。请补全 code/kern/process/proc.c 的 copy_mm() 和 do_fork()，让用户态 fork 真正可用。
操作要求：用 apply_patch 直接改这两个函数及必要的 static 声明，保留 lab5 标记并署名 2412819。别改队友的装载、等待、退出和调度，也别新建文件、改文档或提交 Git。先不要构建，等我统一测试。
输出要求：按下面规格和真实代码完成，最后说清改动、失败清理及还没验证的地方。

[RELY]
先读 proc.c、proc.h、vmm.h、sync.h 和 error.h，不用读其他报告或会话记录。
已有 alloc_proc、setup_kstack/put_kstack、setup_pgdir/put_pgdir、copy_thread、get_pid、set_links、hash_proc、wakeup_proc，以及 mm_create、dup_mmap、exit_mmap、mm_destroy、mm_count_inc、lock_mm/unlock_mm。proc->pgdir 存物理地址，mm->pgdir 存内核虚拟地址；CLONE_VM 表示共享整个 mm。copy_thread 已把子现场 a0 设成 0。set_links 已维护父子关系、进程链表和进程数，不能再重复登记。dup_mmap 和 COW 由另一部分实现。

[GUARANTEE]
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
公开接口不变，必要辅助函数设为 static。

[SPECIFICATION]
## copy_mm
Pre-Condition：current 有效，新 proc 已有独立内核栈但未登记，页表和分配器可用。
Post-Condition：成功返回 0，proc 的 mm、pgdir 和引用计数一致。
Case 1：父进程 mm 为 NULL，子进程继续使用内核页表。
Case 2：CLONE_VM 共享父 mm，只增加 mm 引用，不复制 VMA。
Case 3：普通 fork 创建独立 mm 和根页表，调用 dup_mmap 继承用户映像；页级复制/COW 由该接口负责。
Case 4：申请或复制失败，释放新 mm 的映射、各级页表和 VMA，返回真实错误；父 mm 不被释放，proc 不留下悬空指针。
Requirements：复制时保护父 mm；失败后的父页允许保留合法的单引用 COW 状态。

## do_fork
Pre-Condition：单核环境，current、tf 和进程管理结构有效，stack 是 0 或合法的恢复栈指针。
Post-Condition：父进程得到唯一正 PID，子进程有独立 PCB、内核栈和现场，子现场返回 0，并已可调度。
Case：进程达到上限或准备失败，返回相应错误，按逆序释放本次资源；PID 哈希、父子链和进程数不留下半成品。
Requirements：所有可能失败的准备都在登记之前完成；登记和唤醒保护中断状态，不在这里调度，不重复修改 set_links 已维护的计数。
````

[提示词原始记录](prompt.md#一复制用户进程)

</details>

进程创建和地址空间复制采用两份规格。`proc.c` 的任务负责资源准备、登记和失败清理，`dup_mmap()` 与 `copy_range()` 的任务和 COW 一起实现。 [地址空间复制与 COW 提示词](prompt.md#二地址空间复制与-cow)

#### 实现迭代过程

##### 第一次迭代

两个独立子 agent 分别处理 `proc.c` 的进程复制，以及 `pmm.c`、`vmm.c` 的地址空间复制和 COW 接入。两方各自读取提示词指定的源码，主 agent 负责合入检查和统一运行。

**遇到的问题**　第一次课程评分为 **123/130**。`forktest` 已输出通过，`forktree` 也能创建并回收子孙进程，但最后触发 `init_main()` 中空闲物理页数量不变的断言。

**排查**　在临时副本中统计，`forktest` 结束后物理空闲页少了 3 页，SLOB 空闲块恰好多出 12288 字节，即 3 个完整页。这些页仍在堆空闲链表中，问题定位到原有 `kmalloc.c` 的整页回收路径。

##### 第二次迭代

**解决策略**　补充整页回收的独立提示词，要求维持小块分配行为。`kfree()` 后，从空闲链表摘除页对齐的完整空闲页，再归还物理页分配器。规格同时覆盖仍含活对象的页和跨页合并的空闲块。

<details>
<summary>SLOB 整页回收修正提示词</summary>

````text
[PROMPT]
任务：我的 Lab5 测试里 forktest 能结束，但最后空闲页数对不上。请给 code/kern/mm/kmalloc.c 做最小修正，让 SLOB 归还完全空闲的整页。
操作要求：用 apply_patch 修改真实文件，新增处标注 lab5 2412819。只改这个文件，不动队友代码、课程测试和内存回收断言，不新建文件、不提交 Git，也先不要构建。
输出要求：按下面规格和源码完成，说明为何不会释放还在使用的块，以及哪些测试还需要我运行。

[RELY]
只读 kmalloc.c、kmalloc.h、pmm.h 和 sync.h，不读报告或其他会话记录。
目前 forktest 结束时物理空闲页少 3 页，SLOB 空闲块合计却多 12288 字节。slob_free 会合并相邻空闲块，但 kfree 没有归还其中的完整页面。slob_alloc 已有 size==PAGE_SIZE 时查找失败直接返回的收缩路径，却被入口断言挡住。可用 PAGE_SIZE、__slob_free_pages 和现有中断保护；空闲链表可能有跨页合并的块。

[GUARANTEE]
static void *slob_alloc(size_t size, gfp_t gfp, int align);
void kfree(void *block);
允许新增一个本文件内的 static 回收辅助函数，不改变公开接口或统计函数含义。

[SPECIFICATION]
## slob_alloc
Pre-Condition：分配器已初始化，普通调用仍满足原有小块大小约束。
Post-Condition：保留小块分配行为；允许内部请求一个页对齐的整页，用于从空闲链表取回页面。
Case：整页请求找不到完整空闲页时返回 NULL，不能为回收再申请新页。
Requirements：摘取、切分空闲块保持原有中断保护，不能破坏链表。

## kfree / 回收辅助函数
Pre-Condition：block 为 NULL 或本分配器尚未释放的合法对象。
Post-Condition：原对象释放完成后，将空闲链表里完全空闲且页对齐的整页归还物理页分配器，剩余碎片仍可分配。
Case 1：NULL 无操作；小块与大块对象都保持原来的释放语义。
Case 2：页内还有活对象时不能整页释放；跨页合并块只取出其中真正完整的空闲页。
Requirements：先从空闲链表摘掉整页再归还，避免重复释放；不通过删断言或调整测试基线掩盖问题。
````

[提示词原始记录](prompt.md#五测试后修正-slob-整页回收)

</details>

**最终结果**　课程评分为 **130/130**。`forktree` 的 31 个节点全部结束，最后输出 `init check memory pass.`。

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

`do_exit` 先把活动页表切回启动页表并刷新 TLB，最后一个 mm 所有者释放用户映射和页表。退出进程保留退出码、PID、PCB 和内核栈，进入 `PROC_ZOMBIE`，唤醒等待的父进程并将自己的子进程交给 init。`do_wait` 读取退出码后完成最后的回收。`do_yield` 设置重调度请求，`do_kill` 在同一临界区验证目标、登记 `PF_EXITING` 并唤醒可中断睡眠的目标。 [进程控制实现](../code/kern/process/proc.c)

#### 最终提示词

<details>
<summary>进程退出、让出与终止提示词</summary>

```text
[PROMPT]
任务：在 code/kern/process/proc.c 的模块四标记处让用户进程能够安全退出、主动让出 CPU、请求终止另一进程，与现有 do_wait 构成回收闭环。允许在 code/kern/trap/trap.c 中补充该功能所需的用户态时钟调度点，使纯用户忙循环可在单核上交回 CPU。
操作要求：直接编辑工作区并保留 lab5 注释，署名 2412852。沿用现有数据结构与调度方式，不改 do_wait、fork 复制、公开接口、Trap 汇编或课程测试。报告由主 agent 负责。允许用 /tmp 副本运行联调。本分支 copy_mm 目前拒绝用户 fork，独立副本可以使用只供测试的深复制接线；该接线不得进入交付文件。
输出要求：验证 yield 及 Process Control 自检；在可用的 fork 联调环境中验证 exit、badarg、spin、waitkill。至少从状态或日志验证退出码写回、挂起后唤醒、孤儿接管和页回收。说明修改前可重现的问题、修正和实际结果。

[RELY]
proc_struct 的 mm、pgdir、state、exit_code、flags、need_resched、wait_state、parent、cptr、optr、yptr 描述资源与进程树。cptr 指向最年轻的孩子，optr 指向更年长的兄弟，yptr 反向；set_links 和 remove_links 同时维护全局登记及 nr_process，单纯过继不得再次登记 PID 或改变计数。find_proc 仅查正 PID。WT_CHILD 带 WT_INTERRUPTED。wakeup_proc 唤醒非僵尸并清 wait_state，调用前先确认目标确实在相应状态。
vmm.h 提供 mm_count_dec、exit_mmap、mm_destroy，proc.c 有 put_pgdir，libs/riscv.h 的 lsatp 接收 Sv39 根页表物理地址，另有 flush_tlb。exit_mmap 和 mm_destroy 要求 mm 引用归零。do_wait 在关中断区检查关系与僵尸状态，复制退出码后移除 PID、PCB 与内核栈；被唤醒后若有 PF_EXITING 会 do_exit(-E_KILLED)。schedule 只选择 PROC_RUNNABLE，清除发起者的 need_resched。trap() 只在返回 U 态前处理 PF_EXITING 和 need_resched。当前 IRQ_S_TIMER 仅维护事件与计数，spin 和 waitkill 的忙循环没有 ecall，不设置用户态时钟调度请求就会卡住。

[GUARANTEE]
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
必要时更新 void interrupt_handler(struct trapframe *tf) 的 IRQ_S_TIMER 分支；保留已有时钟重装和日志的语义。

[SPECIFICATION]
do_exit
Pre-Condition：当前进程已登记，有合法父进程。idle 和 init 受保护，调用它们的退出路径属于内核错误。
Post-Condition：合法退出不再回到调用者。当前 PCB 脱离用户 mm，活动 satp 切回启动根页表并刷新 TLB，mm 共享引用减一次，仅最后一个所有者离开时回收用户页、页表和 mm。僵尸保留退出码、PID、PCB 与当前内核栈供父进程回收。
Case 1：父进程在 WT_CHILD 等待时可继续运行并看见完整的退出状态。
Case 2：仍有后代时，把全部直接孩子过继给 init，保持双向兄弟链接正确；已有僵尸孩子可唤醒正在等待的 init。过继前后子进程 PID、全局登记与计数一致。
Requirements：页表切换先于任何相关页表释放。退出码、僵尸发布、父进程唤醒和过继在受单核中断保护的临界区内一致地完成。已成为僵尸的当前进程立即交给调度器。
do_yield
Pre-Condition：current 有效。
Post-Condition：设置当前 need_resched 并返回 0，由现有用户态 Trap 返回路径调度。
do_kill
Pre-Condition：按 int PID 请求。
Post-Condition：有效目标首次收到请求后置 PF_EXITING 并返回 0；可中断睡眠的目标被唤醒以便自行执行退出；目标的退出码由终结路径设置为 -E_KILLED。
Case：非法、未登记、idle/init 和已成僵尸的目标返回错误且不修改状态。重复请求返回 -E_KILLED。tools/test_lab5.c 明确要求 do_kill(-1) == -E_INVAL。
Requirements：查询、状态检查、置位和唤醒在同一个临界区完成。请求者不释放目标仍可能持有的地址空间或内核栈。
时钟调度点
Pre-Condition：IRQ_S_TIMER 正常重装，tf 记录中断前特权级。
Post-Condition：来自 U 态的时钟中断登记重调度请求，沿既有 Trap 尾部进行切换或处理 PF_EXITING；S 态定时中断不引入异步内核抢占。保留计数、时钟和评分钩子的语义。
```

[提示词原始记录](prompt.md#模块四-进程退出让出与终止)

</details>

#### 实现迭代过程

##### 第一次迭代

**遇到的问题**　用户态忙循环不会主动调用 `yield`。复核还发现，一次调度期间也可能收到终止请求，而首次进入 U 态可能经过 `forkrets`。

**解决策略**　U 态时钟中断登记重调度请求，S 态时钟中断继续负责计时。调度返回后重新检查 `PF_EXITING`，来自 U 态的同步异常也在派发服务前检查该标志。 [时钟和 Trap 尾部](../code/kern/trap/trap.c)

**最终结果**　`Process Control` 自检通过。课程用例 `yield`、`exit`、`spin` 通过，集成后的 `waitkill` 验证了等待中的父进程与忙循环子进程的终止及资源回收。

---

### Challenge 1：写时复制（COW）

**负责人：** 2412819-李子谦

#### 设计与状态转换

**需要实现或修改的接口**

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

<details>
<summary>地址空间复制与 COW 提示词</summary>

````text
[PROMPT]
任务：请完成我在 Lab5 的地址空间复制和 COW Challenge，让普通 fork 先共享物理页、写入时再分开。
操作要求：用 apply_patch 改 code/kern/mm/pmm.c、vmm.c、mmu.h、vmm.h；trap.c 只增加 COW 写缺页的接入，不改队友的系统调用和退出逻辑。保留 lab5 标记，新增处署名 2412819，不改 proc.c、课程测试或其他文档，不新建文件、不提交 Git。先不要构建。
输出要求：以真实接口为准，说明修改文件、共享/复制的选择、权限与失败行为，不把未运行的测试说成通过。

[RELY]
先读上述文件、pmm.h、memlayout.h 和 sync.h，不用读其他报告或会话记录。
现有 copy_range(to,from,start,end,share)、dup_mmap(to,from) 声明但未实现。VMA 有起止和 VM_READ/WRITE/EXEC/STACK；mm 有 pgdir、mmap_list 和引用计数。可用 get_pte、pte2page、page_ref、page_insert/remove、alloc_page/free_page、page2kva、tlb_invalidate、vma_create、insert_vma_struct 和 local_intr_save/restore。
页大小 PGSIZE=4096，PTE_SOFT=0x300，软件位 0x100 可定义 PTE_COW。用户写缺页原因是 CAUSE_STORE_PAGE_FAULT，地址在 tf->tval。现在 copy_to_user 直接 memcpy，do_wait 通过它写回退出码。页表回收已有引用计数，不需要另一套释放机制。

[GUARANTEE]
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
int dup_mmap(struct mm_struct *to, struct mm_struct *from);
int do_pgfault(struct mm_struct *mm, uint32_t cause, uintptr_t addr);
bool copy_to_user(struct mm_struct *mm, void *dst, const void *src, size_t len);
允许同模块 static 辅助函数和必要头文件声明。PTE_COW 只用于叶子项；不要新增系统调用或改变公共结构。

[SPECIFICATION]
## copy_range / dup_mmap
Pre-Condition：源、目标是独立有效页表，目标用户区间为空；调用方保护源 mm，区间合法且按页对齐。
Post-Condition：VMA 顺序、范围和权限保留，未映射的洞不凭空分配。
Case 1：share=0 时真正复制已存在页，内容相同但物理页独立，恢复原 COW 页的私有可写语义。
Case 2：share=1 时共享物理页并增加引用；原可写页在父子两侧清 W、置 COW；已有 COW 继续共享，真正只读页只共享且不冒充可写页。普通 dup_mmap 使用这一 COW 路径。
Case 3：中途失败返回错误，已建子映射可由调用者统一回收，不泄漏未插入的物理页；父映射仍合法。
Requirements：父页降权及时刷新 TLB，子进程就绪前不能留下旧可写翻译。

## do_pgfault
Pre-Condition：单核环境，mm 有效，cause 和 addr 来自实际缺页或受控测试。
Post-Condition：只处理合法可写 VMA 中、有效用户叶子项上的 COW 写故障，成功后重试原指令，不能前移 epc。
Case 1：引用大于 1，复制整页，只替换当前映射，旧页和其他进程内容不变。
Case 2：只剩一个引用，直接恢复 W 并清 COW，无需复制。
Case 3：只读 VMA、缺少 COW 标志、非法地址或其他缺页返回错误；内存不足不改变旧映射、内容和引用。
Requirements：引用判断、PTE 更新和 TLB 失效保持一致，处理窗口不能被调度打断；失败仍走原异常退出路径，不把所有缺页都当成 COW。

## copy_to_user
Pre-Condition：mm 为调用者当前地址空间，src 是有效内核缓冲区。
Post-Condition：只有合法可写用户区间才写入；逐页处理 COW 后，经对应物理页的内核映射复制，不能绕过 COW 改到别人的页。
Case：跨页、长度溢出、未映射页和只读页正确检查；失败返回 0，不承诺跨多页写入的事务回滚。mm=NULL 保留原内核地址检查语义。
Requirements：权限来自 VMA 与 PTE 一起判断，不能仅凭 COW 标志给真正只读页提权。
````

[提示词原始记录](prompt.md#二地址空间复制与-cow)

</details>

用户测试与内核自检分别交给独立任务，覆盖用户可见行为和内核页表状态。 [COW 用户测试提示词](prompt.md#三cow-用户测试) · [COW 内核自检提示词](prompt.md#四cow-内核自检)

#### 实现迭代过程

##### 第一次迭代

实现任务接通共享、写缺页和内核写回后，再通过独立测试验证。

**遇到的问题**　用户程序能验证父子内容隔离，但无法观察物理页号、PTE 和引用计数，也难以可靠触发指定位置的分配失败。

**解决策略**　`cowtest` 覆盖数据、栈、多代进程和内核写回。`LAB5_COW_CHECK` 启用的内核自检直接核对物理页号、PTE 及引用计数，并耗尽可分配页来验证失败清理。用户测试故意向只读页写入，预期触发用户异常并以 `-E_FAULT` 结束。

**最终结果**　在 QEMU 4.1.1 的 128 MiB、64 MiB 配置下，内核自检均输出 `check_cow() succeeded!`，用户测试均输出 `cowtest pass.`，并通过最后的内存回收断言。

#### Dirty COW 的联系与受控模拟

Dirty COW 是 Linux 写时复制处理中的竞争条件，可使只读私有映射的写隔离失效。本实验没有 Linux 的文件映射、`madvise`、`/proc/self/mem` 和相同的并发机制，不能原样复现该漏洞。Linux 修复使用独立的 COW 状态，并验证当前页表状态，而非把先前的一次处理当作永久有效的写许可。参考 [课程要求提供的说明](https://dirtycow.ninja/) 和 [Linux 修复提交](https://github.com/torvalds/linux/commit/19be0eaffa3ac7d8eb6784ad9bdbc7d67ed8e619)。

受控模型只在内核自检专用页面上演示：若内核绕过权限直接写共享页的物理别名，另一个 mm 也会观察到修改；随后恢复测试数据，对同一只读地址调用正式 `copy_to_user()`，应被拒绝。它检验“共享不等于有写权限、内核写回也必须遵守隔离”，不把这个确定性模型称为原版 Linux 竞态复现。

---

### Challenge 2：用户程序何时预加载

**负责人：** 2412439-崔迪

#### 预加载与用户映像建立

1. **构建时**，Makefile 用 `tools/user.ld` 把用户程序链接为独立 ELF，再将 ELF 文件字节嵌入内核镜像。 [构建规则](../code/Makefile) · [用户程序链接脚本](../code/tools/user.ld)
2. **引导时**，内核镜像载入物理内存，内嵌的用户 ELF 字节随之进入内存。
3. **运行时**，`user_main` 选中目标 ELF，装载器按 `PT_LOAD` 建立用户页表和栈，复制数据并清零 BSS。`readelf -l` 显示 `testbss` 的可写段文件大小为 0，内存大小为 `0x400000`，这 4 MiB 在装载时分配并清零。 [装载实现](../code/kern/process/proc.c)

#### 与常见操作系统的加载方式比较

以 Linux 上常见的 `execve` 为例，内核按路径从文件系统取得 ELF 并建立文件映射，程序页可按需调入，动态链接程序还可由解释器装载共享库。Lab 5 采用内嵌镜像简化可执行文件的来源，可以直接验证 ELF 装载、地址空间切换和 U/S 特权级切换。

---

### 分支任务：双重 GDB 调试系统调用及返回

**负责人：** 2412852-梁靖泽

梁靖泽使用带调试符号的 QEMU 7.0.0 与宿主 GDB 12.1 跟踪模拟器，用 RISC-V 交叉 GDB 观察 uCore 和用户程序。选取 `yield` 的第一次 `getpid`，可连续观察调用号 18 经 `ecall` 传入、内核处理及 PID 2 经 `sret` 返回的过程。 [调试任务记录](prompt.md#双重-gdb-分支任务)

#### 调试步骤

在 `code` 目录构建并启动宿主 GDB。进入 GDB 后执行 `run`。

```sh
DEFS=-Wno-error=int-conversion make build-yield
gdb --args qemu-system-riscv64 -machine virt -accel tcg,thread=single \
  -nographic -bios default -kernel bin/ucore.img \
  -S -gdb unix:/tmp/lab5-guest.sock,server=on,wait=off
```

在另一个终端的 `code` 目录启动 `riscv64-unknown-elf-gdb bin/kernel`，执行 `target remote /tmp/lab5-guest.sock` 和 `add-symbol-file obj/__user_yield.out`。从反汇编定位 `ecall`，在该地址设置硬件断点，单步进入 `__alltraps` 并观察栈交换。宿主在 `helper_raise_exception`、`riscv_cpu_do_interrupt`、`helper_sret` 和 `riscv_cpu_set_mode` 设断点，按 PC、异常号或 `sepc` 筛选。来宾在 `sret` 处用 `$sepc == 0x8000aa` 筛选本次返回。表中的地址来自当时的构建，重建后应以反汇编和陷入现场为准。

#### 实测结果与 TCG 分析

| 观察点 | 实测结果 |
| --- | --- |
| U 态执行 `ecall` 前 | PC `0x8000a6`，`a0=18`，`sp=0x7fffffd0`，`sscratch=0xffffffffc04a8000` |
| QEMU 送入 S 态 | `priv=0 → 1`，`medeleg` 第 8 位置位，`scause=0x8`，`sepc=0x8000a6`，`SPP=0`，PC 跳到 `stvec=0xffffffffc0200e0c` |
| 来宾执行栈交换 | `csrrw sp,sscratch,sp` 后，`sp=0xffffffffc04a8000`，`sscratch=0x7fffffd0` |
| 执行 `sret` 前 | PC `0xffffffffc0200ed2`，`sepc=0x8000aa`，`a0=2`，用户 `sp` 已恢复，`sscratch` 保存内核栈顶 |
| 返回 U 态 | `priv=0`，来宾在 `0x8000aa` 执行 `sext.w a0,a0`，`a0=2` |

TCG 的 `trans_ecall` 生成异常 helper 调用。宿主回溯实际显示 `helper_raise_exception ← code_gen_buffer ← cpu_tb_exec`。QEMU 写入陷入现场时，`sepc` 仍指向当前指令，由 uCore 把返回地址推进 4 字节。`trans_sret` 调用 `helper_sret`，按 `SPP` 恢复特权级、按 `SPIE` 恢复中断状态，以 `sepc` 为新 PC 并结束当前翻译块。翻译日志同时观测到 `call raise_exception`、`call sret` 和 `exit_tb`。

两次双重 GDB 实验都将来宾事件与 QEMU 的宿主实现对应起来。Lab 2 观察的是 TCG 执行来宾访存时的软件 TLB 和地址翻译，软件 TLB 未命中后，`riscv_cpu_tlb_fill` 调用 `get_physical_address` 查询来宾页表。Lab 5 观察的是 `ecall` 和 `sret` 经 TCG 翻译后如何调用 helper、更新来宾的特权级与 CSR，并从新的 PC 继续执行。

#### 问题排查与 AI 协作

最初尝试用已有交叉 GDB 调试 QEMU 的 x86-64 宿主进程时，发现该版本只支持 RISC-V 来宾，随后改用单独的宿主 GDB。子 agent 提醒，`-O2` 可能内联用户调用桩，主 agent 随后用用户 ELF 的反汇编确认了 `getpid` 对应的 `ecall`。首次进入 U 态与系统调用返回共用一条 `sret`，所以用 `sepc` 条件区分两次命中，并用 `-d in_asm,op` 的日志核对。宿主 GDB 退出时曾触发 `libthread_db` 断言，复测时跳过该库并等待 QMP 应答，再结束调试。

---

## 五、测试与验证

<a id="测试与验证"></a>

### 测试结果

| 日期 | 环境与启动方式 | 课程评分 |
| --- | --- | --- |
| 2026-12-06 | `e3e532a`，临时容器，QEMU 4.1.1，课程脚本默认使用 `-device loader` | 13 个用例通过，130/130 |

`0a18276` 与 `e3e532a` 的 `code/` 内容相同。课程评分覆盖 `badsegment`、`divzero`、`softint`、`faultread`、`faultreadkernel`、`hello`、`testbss`、`pgdir`、`yield`、`badarg`、`exit`、`spin` 和 `forktest`。 [评分入口](../code/Makefile#L266) · [课程评分脚本](../code/tools/grade.sh#L314)

| 测试 | 结果与检查点 |
|------|--------------|
| 编译 | 普通构建、`build-cowtest` 和开启 `LAB5_COW_CHECK` 的构建通过 |
| `forktest` | 父子返回值、批量 fork、等待回收通过，最后输出 `init check memory pass.` |
| `forktree` | 另行运行，实际输出 31 个树节点，全部退出后通过内存回收断言 |
| `waitkill` | 依次输出 `wait child 1.`、`kill parent ok.`、`kill child1 ok.` 和 `init check memory pass.` |
| `cowtest` | 数据、栈、跨页写、多子进程与孙进程隔离、`waitpid` 内核写回、重复只读写保护均通过 |
| COW 内核自检 | 五组断言通过：复制与映射洞、缺页分离/单引用/深复制、用户写回与非法权限、真实内存耗尽及部分复制清理、权限绕过的受控模型 |
| 降低内存 | COW 内核自检与 `cowtest` 在 128 MiB、64 MiB 下均通过，最终空闲页数恢复 |
| SLOB 定向回归 | 仅在临时副本加入测试：交错申请/释放小块并检查仍存活对象的数据、重复四轮回收、页大小及多页大块、`kfree(NULL)`；两种内存配置均通过，最终物理空闲页数恢复 |
| 模块二独立验证 | 用临时桩验证 `hello`、4 MiB BSS 清零、非法写回指针后重试、部分 ELF 装载失败回收，以及从旧用户栈上的 ELF 切入新映像。 |
| 模块一与四个人验证 | `Syscall` 自检检查 `getpid`、非法调用号和 `epc`。`Process Control` 自检检查让出标志与非法 PID。单项运行了 `yield`、`pgdir` 和两项非法读取测试。 |

### 复现命令

在 `code` 目录构建并启动普通 `cowtest`。

```sh
make clean
make -j4 build-cowtest
make qemu
```

启用 `LAB5_COW_CHECK` 后，用同一个用户程序验证内核自检。

```sh
make clean
make -j4 DEFS=-DLAB5_COW_CHECK build-cowtest
make qemu
```

切换宏前先清理旧目标文件。通过时应看到 `check_cow() succeeded!`、`cowtest pass.` 和 `init check memory pass.`。向只读页写入时会打印预期的用户异常信息。进入内核监视器后，可依次按 `Ctrl-a`、`x` 退出 QEMU。

复测内存容量时，使用同一自检镜像，分别以 128 MiB 和 64 MiB 启动 QEMU。

```sh
qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img -m 128M
qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img -m 64M
```

在临时源码副本中用课程原有目标评分，并指定独立的评分目录。SLOB 的定向诊断和回归也在临时副本中进行。

```sh
make grade GRADE_TMP="$(mktemp -d /tmp/lab5-grade.XXXXXX)"
```

### 验证边界

非空用户 mm 的 `CLONE_VM` 路径和 `do_fork()` 各准备阶段的失败回滚经过源码检查。运行时的 OOM 测试覆盖 COW 分离及页范围复制失败。Dirty COW 相关验证限于挑战小节中的受控模型。编译仍会报告原有 `kmalloc.c` 的整数转指针警告，以及 `testbss` 故意越界测试的警告。

### 测试截图

图 1. 开启 `LAB5_COW_CHECK` 后，`cowtest` 镜像编译并链接完成。

![开启 LAB5_COW_CHECK 后，cowtest 镜像编译并链接完成](images/lab5-cow-build.png)

图 2. `make qemu` 启动默认用户程序 `exit`，输出 `exit pass.` 和 `init check memory pass.`。

![QEMU 运行默认 exit 用例并通过内存回收检查](images/lab5-qemu-exit.png)

图 3. `make grade` 的 13 个用例均通过结果与输出检查，总分 130/130。

![课程评分结果，13 个用例全部通过，总分 130/130](images/lab5-grade.png)

---

## 六、实验总结与收获

### 对操作系统的理解

| 操作系统原理 | 本实验中的体现 |
| --- | --- |
| 受控的特权级切换 | `ecall`、`stvec`、两套栈和 Trapframe 共同建立用户与内核边界。 |
| 进程状态与资源所有权 | 僵尸保留退出码和 PID。地址空间随最后一个 mm 所有者释放，PCB 和内核栈由父进程回收。 |
| 调度与等待唤醒 | `yield` 主动让出，用户时钟触发重调度，`WT_CHILD` 将父进程睡眠与子进程退出关联。 |
| 进程复制与地址空间 | `fork` 为子进程准备独立的 PCB、内核栈和现场。COW 在独立页表间共享物理页，`CLONE_VM` 共享整个 mm。 |
| 逻辑权限与硬件映射 | VMA 记录允许的访问。COW 暂时撤掉 PTE 写权限，保留可写 VMA 的逻辑权限。写故障通过 VMA 和 PTE 校验后，引用计数决定复制还是恢复写权限，也决定旧页何时释放。 |
| TLB 一致性 | 切换根页表、撤销映射和修改写权限后需要更新硬件翻译缓存。 |

**本实验范围以外的原理**

- 多核同步、跨核 TLB shootdown 和内核抢占。
- 完整的进程信号机制。
- 文件后备映射、动态装载、按需调页、页面置换和交换空间。

### AI 协作开发的经验

提示词写明现有接口、修改范围和成功或失败时的资源状态。进程复制与 COW 任务可以据此独立实现，合入后再用共同的测试检查接口之间的配合。用户用例验证可观察行为，内核自检检查页表和引用计数，课程评分检验规定的 13 个用例。SLOB 的排查还表明，恢复到堆空闲链表的字节数和物理空闲页数应一起核对，才能区分页表泄漏与整页回收遗漏。

---
