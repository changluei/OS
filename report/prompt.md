# Lab 5 提示词记录

按模块汇总 Lab 5 的规格与提示词。提示词中的前置状态来自发出任务时的源码，实际交付和验收结果见 [实验报告](report.md)。

## 模块一 用户态系统调用

**负责人：** 2412852—梁靖泽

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

## 模块二 创建并加载第一个用户进程

### 一、首个用户进程的创建、装载与回收

**负责人：** 2412439—崔迪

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

### 二、Challenge 2：用户程序何时预加载

**负责人：** 2412439—崔迪

````text
[PROMPT]
任务：结合 Lab5 的真实构建和装载流程，回答用户程序何时预加载、与常用操作系统有什么区别，以及为什么这样设计。
操作要求：只更新 report/report.md 中崔迪负责的 Challenge 2 小节，保留报告模板和其他成员内容，不改代码、不新建文件或目录。
输出要求：用自己的话写清流程并指出源码依据；没有运行的命令和没有观察的数值不要写成实测。

[RELY]
阅读 code/Makefile、code/tools/user.ld、code/kern/process/proc.c 中的用户程序选择宏、user_main、kernel_execve 和 load_icode。Makefile 把独立用户 ELF 作为二进制数据链接进内核，运行时仍需按 PT_LOAD 建立用户映射；p_filesz 与 p_memsz 不是一回事。

[GUARANTEE]
交付该小节的 Markdown 分析，回答三个问题；这是理论分析任务，不新增或修改函数接口。

[SPECIFICATION]
## 预加载时机与加载方式分析
Pre-Condition：已核对当前构建规则和装载源码，区分 ELF 文件字节、用户物理页及用户页表。
Post-Condition：分清构建时编译链接、引导时镜像载入物理内存、运行时建立用户映像三个阶段，说明用户 ELF 已在内存不等于用户进程已装载。解释 BSS 为什么需要装载时分配并清零；对比常用操作系统从文件系统取得 ELF、建立映射和按需调页的方式，说明本实验内嵌程序是为简化文件来源、集中验证进程装载和特权级切换。
Requirements：引用真实文件或函数作为依据，不能声称内嵌 ELF 在构建时已有用户页表，也不能把本实验描述成已实现文件系统装载、动态链接或按需换页。
````

## 模块三与 Challenge 1

### 一、复制用户进程

**负责人：** 2412819—李子谦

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

### 二、地址空间复制与 COW

**负责人：** 2412819—李子谦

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

### 三、COW 用户测试

**负责人：** 2412819—李子谦

````text
[PROMPT]
任务：请给我的 Lab5 COW 写一份能实际跑的用户测试，只新增 code/user/cowtest.c。
操作要求：用 apply_patch 写真实文件，署名 lab5 2412819。不要改分配器、内核、课程原有测试、Makefile 或报告，不创建目录，不运行构建、不提交 Git。
输出要求：说明每组断言验证什么、哪些需要内核级测试，别靠只打印成功充当验证。

[RELY]
读 code/user/forktest.c、forktree.c、exit.c、badarg.c、user/libs/ulib.h、stdio.h 和 tools/user.ld，不用读其他报告或会话记录。
已有 fork、waitpid、yield、exit、getpid、assert、cprintf；父 fork 返回子 PID，子返回 0。进程退出码可由 waitpid 获取，非法写入应以 -E_FAULT 退出。没有 mmap、madvise、文件系统或 Linux /proc 接口，不能在这个实验里直接复现原版 Dirty COW。
内核另外实现 PTE_COW、写缺页和 copy_to_user；用户程序看不到 PTE、引用计数，不要伪造这些观测。

[GUARANTEE]
int main(void);
辅助测试函数设为 static，不依赖新增系统调用。

[SPECIFICATION]
## main / 各测试
Pre-Condition：用户 fork、wait、exit 已接入，单核调度可用。
Post-Condition：所有子孙进程正常等待回收，父子返回值和数据隔离均通过断言后才输出 cowtest pass.。
Case 1：覆盖独立数据页、栈以及跨页写入；父和子各自改内容，核对另一方仍保留原值，不能仅检查退出码。
Case 2：多次 fork 和孙进程 fork 后各自写页，检查多级共享隔离；子进程退出后父再写仍正常。
Case 3：把 waitpid 的退出码写回地址放在 fork 后尚未被父写过的独立数据页，验证内核写回不会绕过 COW。
Case 4：子进程尝试写真正只读的段，父检查它以 -E_FAULT 结束；重复 fork/退出/等待后继续可用。
Requirements：用 volatile、明确页对齐和 yield/等待组织顺序，避免编译器消掉写入或父在验证前已覆盖原值。普通用户态结果不能证明实际共享物理页或 OOM 回滚，这些留给内核自检。
````

### 四、COW 内核自检

**负责人：** 2412819—李子谦

````text
[PROMPT]
任务：用户态测试看不到页表，请再给我的 Lab5 COW 加一组内核自检，验证实际共享、引用和失败清理。
操作要求：只用 apply_patch 改 code/kern/mm/vmm.c，新增 static 测试函数，在现有 check_vmm() 中用 LAB5_COW_CHECK 宏控制调用，默认构建不运行。保留课程原有测试，署名 lab5 2412819，不新建文件、改实现或提交 Git，也先不要构建。
输出要求：说明每组断言及测试边界，发现实现问题就报告，不为通过测试修改分配器。

[RELY]
读 vmm.c/vmm.h、pmm.c/pmm.h、mmu.h、memlayout.h、error.h 和 sync.h，不用读其他报告或会话记录。
已有 dup_mmap、copy_range、do_pgfault、copy_to_user、mm_create/mm_map/exit_mmap/mm_destroy，以及 alloc_page/free_page、get_pte、page_insert、page_ref、page2kva 和 boot_pgdir_va。PTE_COW=0x100；普通复制使用 COW，copy_range 的 share=0 保留深复制。mm 的根页表可用一页独立分配并复制启动页表；测试结束先撤销用户映射和中间表，再释放根和 mm。只通过接口、PTE 和公开引用计数检查，不读取分配器私有链表。

[GUARANTEE]
static void check_cow(void);
允许必要的 static 测试辅助函数；测试在 vmm_init 阶段运行，不依赖用户程序或 current 已初始化。

[SPECIFICATION]
## check_cow
Pre-Condition：物理页与内核映射已初始化，单核，尚未运行普通用户进程。
Post-Condition：所有测试 mm、VMA、页面和页表都被回收，最终空闲页数与基线一致；所有断言通过才输出 check_cow() succeeded!。
Case 1：复制多个 VMA 和映射洞，直接核对父子物理页相同、引用增加、双方写位清除；只读页没有 COW 标志。
Case 2：核对共享写故障后物理页分离、整页内容一致、父内容不变；单引用恢复写权限不多分配页；再次 fork 和 share=0 的深复制仍正确。
Case 3：核对跨页 copy_to_user 的隔离，以及只读 VMA、假 COW 标记、非写故障和非法地址均不能获得写权限。
Case 4：用测试自身持有的页耗尽分配器，验证 COW 故障和复制失败不损坏原映射、引用和内容；归还所有持有页并清理部分目标地址空间，资源恢复。
Case 5：只在这组专用测试页上模拟“内核绕过权限直接写共享物理页”的错误，断言另一个 mm 的只读内容会被影响，再恢复；正常 copy_to_user 必须拒绝同样请求。这只是 Dirty COW 类权限绕过的受控模型，不冒充 Linux 原版竞态复现。
Requirements：不切换生产页表、不改当前进程、不注入永久分配失败开关；测试记录不占大内核栈，耗尽测试期间不申请需要额外内存的日志或对象。
````

### 五、测试后修正 SLOB 整页回收

**负责人：** 2412819—李子谦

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

## 模块四 进程退出、让出与终止

**负责人：** 2412852—梁靖泽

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

## 双重 GDB 分支任务

**负责人：** 2412852—梁靖泽

以下是根据调试记录整理的任务描述。

用宿主 GDB 跟踪 QEMU 的异常与特权级切换，用来宾 GDB 跟踪 uCore 和用户态调用桩。选择会返回的 `getpid`，用反汇编定位优化后的 `ecall`，记录 Trap 前后的寄存器、两栈交换和 `sret` 返回地址。根据 QEMU 现场和 TCG 日志说明指令翻译与续执行，并记录宿主与来宾 GDB 架构选择、条件断点和退出阶段的排查过程。
